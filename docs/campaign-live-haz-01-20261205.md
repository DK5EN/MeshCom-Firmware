# Campaign LIVE-HAZ-01: fix the live hazards of the source census

Resume point and fix plan for the hazards in
[code-audit-20261205-live-hazards.md](code-audit-20261205-live-hazards.md) (backlog row `LIVE-HAZ-01`). Written for one
`/orchestrate-waves` run on `fork-dev`. Nothing is implemented yet.

## Status

- 2026-12-05: plan written. Sites re-checked at `0a89159c` (no `src/` change since the audit commit `f09c1263`):
  LIVE-01, -02, -03, -05, -10, -12, -13, -17, -18, -19 match the audit's lines.
- 2026-12-05: operator decisions D1-D8 recorded below.
- 2026-12-05: AppLink follow-ups A1-A4 added (operator, after the AppLink wishlist campaign), decisions D9, D10.
  Campaign runs in the AppLink session on `fork-dev`.
- 2026-12-05 W0 done (findings below). W1 done: `num_parse.h` date parsers (strict: the dot format no longer
  accepts extra spaces, a sign or trailing text), `clock_valid.h`, `softser_rx.h`; gate `--changed` 414 steps OK.
- 2026-12-05 W2 done: LIVE-01, -02, -03, -05, -07 to -10, -12 (T-Deck site), -13 to -19, the 11 T-Deck and 4
  `sendDisplayPosition` `sscanf` sites, AppLink A1 (BLE drain loops and AppLink stop while a phone text is pending;
  `alConnRx` returns the bytes consumed, the glue keeps the rest), A2 (lockout tick every pass), A3 (`--applink off`
  over AppLink queues neither the AL JSON nor the node settings), D10. Advisor: two must-fix (ESP32 recv after a text
  that ends a read; tick placement) plus five smaller items fixed, re-check APPROVED. Gate `--changed` 426 steps OK,
  4922 Unity cases; `t_deck`, `t_deck_pro`, `t5_epaper` build. Formal drift `netconsole` accepted (the TRNG refusal is
  the model's FAIL path without the send).
- W2 notes: `mcBuildYear()` had to be C++11 (boards compile gnu++11); `native_clock_valid` now builds gnu++11. LIVE-08:
  UTC = local - offset (subtract; the plan's "added" was wrong); negative offsets were ignored before. LIVE-17:
  `#if INSTRUMENT_ENABLED` (the macro is always defined, 0 or 1). `--setrtc` help text now `d.m.yyyy h:m:s` (the
  parser always read that order). Stricter input: T-Deck fields refuse `+2` and hex, `010` is now 10; `--setrtc`
  refuses extra spaces. LIVE-02 reply goes to the serial log (`setRTCNow` has no reply channel).
- W3 scope change: the read-ahead found 37 year-literal comparisons, not 16; 32 are clock gates and follow D2, the 5
  date-range checks (`cet_restamp.h`, `cet_age.h`, `gps_filter.cpp`, the upper bound in `topo_ui.cpp`) stay. W3 gets
  two clock writers (clock-a 19 sites, clock-b 13 sites).
- Follow-ups (not fixed): `ui_deckpro_port.cpp:314`, `t5-epaper/ui_port.cpp:447` return an uninitialised struct on a
  failed bq27220 read (old); web send path clears a pending phone text flag (lead from W0); nRF52 AppLink glue builds
  `AlConnInfo` twice and `s_rxSlot` is unused there (nits).
- 2026-12-05 W3 done: LIVE-04 (ESP32 `save_settings()` logs `[SETST];save;fail;nvs_open` and
  `[SETST];save;fail;nvs_write;<n>`; nRF52 lines in `settings_store_nrf52.cpp` aligned to `save;fail;<reason>`, a
  first rename failure that the retry repairs stays `save;rename_failed`), LIVE-12 (33 clock gates on the build-year
  floor, polarity pinned per file), A4 (read hint in `byte_fifo_t`, consecutive replay reads cost no scan step).
  Advisor APPROVED, no must-fix. Gate `--changed` 430 steps OK, 4948 Unity cases; `t_deck_pro` builds. Two older
  pins (`native_display_clock`, `native_au_schedule`) and the web live extract follow the new gate text.
- W3 known limits (accepted, not fixed): when the phone ring is full and traffic is live every push still drops
  the read hint, so a replay then falls back to the scan; a build made just after New Year UTC treats the clock of
  nodes west of UTC as invalid for up to about 12 h (the floor comes from `__DATE__`); nRF52 counter and legacy CRC
  file write failures also print the `[SETST];save;fail` line (shared `writeFileAtomic`, still a lost write).
- 2026-12-05 W4 done (D6): `command_functions.cpp` 20 console sites and `aprs_functions.cpp` 6 received-payload
  sites check the parse result and keep the setting/field on bad input. `--btcode` garbage (and `0abc`, `0x...`) no
  longer switches BLE security off (0 only from 1..6 zeros); `--maxv`, `--softser` baud/pins enforce the
  `config_json.h` ranges; `--touch tap|down` needs coordinates; APRS float tags ignore inf/nan (differential oracle
  `test_aprs_pos_scan` follows). Already checked: 12 command sites. LIVE-11 done early: the millis detector in
  `code-quality-2.0.md` also sees a digit before the operator (old pattern 0 hits at the W1 commit, new 1 = LIVE-10;
  0 at HEAD). Advisor APPROVED, nits applied. Gate `--changed` 434 steps OK, 4974 Unity cases.
- W4 known limits: a non-numeric APRS lat/lon still decodes as 0.0 (old behaviour, pinned by the oracle); `--btcode
0` is still not limited to an authenticated connection (old).
- 2026-12-05 W5 done, bench on `3b5107c1` (normal builds, 2 dBm, identity guard ok on all three): A1 DK5EN-90 sent
  three DMs to DK5EN-1 in one TCP write, all three received; a setter on DK5EN-1 (ESP32) and DK5EN-90 (nRF52) prints no
  `[SETST];save;fail` line (RAK: `save;ok`); 20/20 net console logins on DK5EN-92; clocks valid (DK5EN-1 NTP after
  boot, DK5EN-90 NTP, DK5EN-92 GPS); two full AppLink replays on DK5EN-90 byte-identical (10 frames, no gap, no hole).
  AppLink off again on every node. Docs: audit status column, defect catalogue section 2o, BACKLOG row closed into
  the archive, follow-up rows `LIVE-I2C-01`, `LIVE-FU-01..03`, RESUME.
- W5 finding (old, not fixed): the ESP32 start date is stamped from the clock restored from flash before NTP answers
  (DK5EN-1: boot 20:06, start date 18:18:08), because the clock source then reads `CPU`, not `INIT`
  (`LIVE-FU-01`).
- 2026-12-05 W6 done: full host gate `--stage 1,2` 434 steps OK (pytest 2375 passed), `t_deck`, `t_deck_pro`,
  `t5_epaper` build. `/fable-review` of `2bac29d4~1..b1f85a82`: six finders, about 40 candidates, four Opus verifiers;
  verdict [archive/live-haz-01-fable-verdict.md](archive/live-haz-01-fable-verdict.md).
- 2026-12-05 W7 done (review fixes): `--utcoff` and the station-file timezone accept only -12..+14 h (the clamp in
  `getUnixClock()` and the raw add-back in MHeard disagreed, a W2 regression); `--settime` and phone time no longer
  write the RTC chip without the build-year floor and field ranges (old); the ESP32 web send keeps a pending phone
  text instead of clearing its flag (old lead); `[APPLINK];rx_held_dropped;bytes=N` on close; `bf_reset`/`bf_attach`/
  `bf_detach` clear the read hint; six weak pins tightened, each shown red on its reverting mutation. Advisor: one
  must-fix (RTC pin did not require the reject to leave the handler), fixed and shown red on three mutations. Gate
  `--changed` PASS, 4980 Unity cases; `t_deck`, `t_deck_pro`, `t5_epaper` build.
- 2026-12-05 W8 done (follow-ups, operator "fix it"): start date only from a real clock source (`LIVE-FU-01`, both
  platforms; phone time labels its source; ESP32 keeps a real source instead of relabelling it `CPU` while NTP is
  silent, advisor must-fix). BLE PIN bypass closed: the app PIN was checked only in the hello, so any BLE client could
  send `--btcode 0`, `--passwd`, WiFi credentials or callsign without it; BLE frames other than the hello are now
  dropped until the PIN hello passed (AppLink, serial, console unchanged). APRS: non-numeric lat/lon and a missing
  hemisphere reject the position (was 0/0); the pos-scan oracle follows, its range rule now applies whatever the
  reference returns. AppLink ESP32: the receive loop start slot rotates, so a busy client cannot starve a second
  login. Gate `--changed` PASS twice; `t_deck`, `t_deck_pro`, `t5_epaper` build. Bench: BLE frame without hello
  changed `--utcoff` on the old firmware (DK5EN-92), is dropped on the new one (DK5EN-1 ESP32, DK5EN-90 nRF52), a
  hello-first session still applies it; DK5EN-1 start date 21:06:24 after a 21:06:16 reboot (persisted 20:51:58).
  DK5EN-92 (replugged, flashed W8): the same frame without hello is now dropped (`--utcoff` stays 1.0),
  start date 21:10:34 from GPS after the flash.
- 2026-12-05 LIVE-FU-02 closed: e-paper battery status and the shared `getCharingFinish()` check the bus read;
  extudp sends no position JSON for a rejected payload; nRF52 AppLink info built in one helper, `s_rxSlot` removed.
  Advisor: one must-fix (`getCharingFinish()`), fixed with a pin. Gate PASS; `wiscore_rak4631`, `t_deck_pro`,
  `t5_epaper` build.
- Campaign complete.

## W0 findings

- s1 drivers: no `bq27220` getter checks the I2C result; the four status getters (`:440-463`) always return true;
  callers (`ui_deckpro_port.cpp:315-328`, `t5-epaper/ui_port.cpp:448-461`, `ui_deckpro.cpp`,
  `loop_actions_esp32.cpp:432-434`) use the values without an error path. `touch_gt911_init()`
  (`t5epaper_main.cpp:315-336`) returns true when `touch.begin()` fails; the peripheral table (`:642`) records it.
  `udpWriteRaw_nrf52()` always returns true; its only caller (`nrf_eth.cpp:452`) discards it. No shared sensor clamp
  helper exists (inline `isnan`/`isfinite` in `bmx280.cpp`, `settings_store.cpp`).
- s3 settings: ESP32 `save_settings()` (`esp32_flash.cpp:746`) is silent on every failure (`preferences.begin`, the
  `put*` results in `saveFieldToPreferences` `:151-184`, no commit check); only the load-window refusal logs. nRF52
  already logs `[SETST];save;<reason>` on malloc, overflow, write, rename (`settings_store_nrf52.cpp:116ff`); its
  read-side open failure (`:89-90`) is silent. Suites: `native_esp32_flash_lifecycle`, `native_esp32_settings_nvs`,
  `native_nrf52_settings_paths`, `native_settings_store`; fake `Serial.captured()`. No ESP32 test forces an NVS write
  failure yet (the `Preferences` stub may need an injection switch).
- s4 phone text (A1): every inbound path is affected, not only AppLink. ESP32 BLE (`esp32_main.cpp:5043`) and nRF52
  BLE (`nrf52_main.cpp:2096`) drain the whole `bleQueue` (depth 5) before the consumer (`esp32_main.cpp:5056`,
  `nrf52_main.cpp:2119`); AppLink ESP32 and nRF52 dispatch every frame of one read. D9 applies: applink-b also owns the
  two BLE drain loops in W2. Lead (not fixed): the web send path (`web_functions.cpp:4553-4557`) sets and clears
  `hasMsgFromPhone` around its own send and can clear a pending phone text's flag.
- s2 `sscanf` census: 54 sites outside the three planned ones; 29 read outside input without a field-count check:
  `command_functions.cpp` 19 (1436, 1517, 2316, 2367, 4346, 4468, 4477, 4486, 4563 `--btcode`, 5680, 5747, 5834,
  5904, 6049, 6076, 7802, 7853, 7863, 7902), `aprs_functions.cpp` 6 (651, 652, 653, 704, 740, 868),
  `loop_functions.cpp` 4 (3878, 3911, 3960, 4007; to W2 writer `time`). Also `command_functions.cpp:7780` (`--touch`)
  checks only `>= 1`. W4: writer `cmd` (`command_functions.cpp`, 20 sites), writer `aprs` (`aprs_functions.cpp`, 6).

## Scope

- **Fixed here:** LIVE-01 to LIVE-05, LIVE-07 to LIVE-19, plus every other `sscanf` site that reads outside input (D6).
- **Also fixed here:** the AppLink follow-ups A1-A4 (table below) from
  [campaign-applink-wish-20261205.md](campaign-applink-wish-20261205.md).
- **Deferred:** LIVE-06 (I2C) as its own backlog row (D1).
- **Backlog only, no code:** the hardening gaps and the census leads of the audit (D7).
- **Upstream:** not part of this campaign (D8). The fixes land on `fork-dev` only; an upstream port is a later
  decision.

## Ground rules for every wave

- Every fix gets a regression test that fails before and passes after. The "before" is a real run against the unfixed
  code, pasted in the writer's report. Prefer a test of a pure header (seam); a source pin (a suite that reads the file
  through `test/support/repo_file.h` and asserts the bad pattern is gone) is the fallback where no seam reaches the code,
  and the plan says so per item.
- Minimal edits: no rewrites or refactors beyond the fix shape, so a later upstream port stays cheap.
- Writers run only their own native env (`pio test -e native_<x>` through the scratchpad `piolock.sh`, never bare
  `pio test`). Board builds, the whole Unity set and `tools/regression.sh` belong to the gate.
- The orchestrator alone edits `platformio.ini` (new `[env:native_*]` sections), regenerates the effective-config golden
  and the suite inventory (`python3 tools/suite_map.py --write`), and commits.
- Gate per wave: `tools/regression.sh --changed`, plus the extra board builds named per wave. Advisor pass (Opus 5.5,
  medium, fresh agent) before every behavioural commit. One commit per wave, explicit paths.
- No flashing, no serial port, no TX inside a writer wave. Bench work is a single orchestrator step (W5), under the bench
  rules (identity guard, 2 dBm, group 9999 or own DMs, `lsof` before opening a port, DK5EN-98 untouched).

## Operator decisions (2026-12-05)

| #   | Question                                     | Decision                                                                                                                                                                                                                                                                                                |
| --- | -------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| D1  | LIVE-06 I2C                                  | Deferred. Own backlog row: bus timeout, checked reads, the 16 `Wire.end(); Wire.begin()` pairs, lock and stuck-SDA recovery.                                                                                                                                                                            |
| D2  | LIVE-12: which year makes the clock valid    | No fixed year ("today it is 2026 and 2027 is upcoming"): a build-date floor. The clock is valid when its year is at least the firmware's build year (from `__DATE__`, as `fw_tls_time.h` already does for TLS). The predicate takes the floor as a parameter, so tests do not depend on the build date. |
| D3  | LIVE-04: where a failed settings write shows | One always-on `[SETST];save;fail;<reason>` line inside `save_settings()` on both platforms. No change to the return type or to any reply; the 239 call sites stay as they are.                                                                                                                          |
| D4  | LIVE-05: random source fails at login        | No additional hardening (no retry, no counter): the login attempt is refused when `mcRandomFill()` reports failure, so no nonce is built from stack bytes.                                                                                                                                              |
| D5  | LIVE-07 soft-serial reader                   | Fixed 256-byte buffer with a drop counter now, keep the 6 s wait. A non-blocking reader becomes a backlog row.                                                                                                                                                                                          |
| D6  | The other `sscanf` sites                     | Fix every site that reads outside input (external serial, network, BLE/phone, console, web, files) in this campaign. Sites on constants or own formatted strings stay.                                                                                                                                  |
| D7  | Hardening gaps and census leads              | Backlog only, no code.                                                                                                                                                                                                                                                                                  |
| D8  | Upstream                                     | Later; not part of this campaign.                                                                                                                                                                                                                                                                       |
| D9  | A1 on BLE                                    | If W0 (s4) finds the same text-buffer overwrite on a BLE path, fix it in this campaign with the same fix (writer applink-b, `src/phone_commands.cpp`).                                                                                                                                                  |
| D10 | D4 counter in the AppLink login log line     | Remove it, so all three login sites follow D4.                                                                                                                                                                                                                                                          |

Defaults that need no decision: `tm_isdst = 0` (the fields are UTC, no TZ is set on the nodes); `nodetype` (LIVE-13)
initialised to an empty string, which keeps the one-column layout (`%-1.1s` prints a space) unless the history shows an
intended value.

## Hazard to wave map

| Id      | Wave | Writer       | Files (exclusive in that wave)                                                                                                 | Fix                                                                                                                                      | Regression test                                                                                                                                                                                           |
| ------- | ---- | ------------ | ------------------------------------------------------------------------------------------------------------------------------ | ---------------------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| LIVE-01 | W2   | serial       | `src/softser_functions.cpp`                                                                                                    | Parse the 14-digit stamp with `mcParseCompactDateTime()` (W1); call `MyClock.setCurrentTime()` only on success; log a reject             | `test_num_parse` cases (short, non-digit, month 13, Feb 30); source pin that the `sscanf` is gone                                                                                                         |
| LIVE-02 | W2   | serial       | `src/rtc_functions.cpp` (parse lines `:88-92` only)                                                                            | `mcParseDotDateTime()` (W1); no `rtc.adjust()` on failure; error reply to the caller                                                     | `test_num_parse` cases; source pin                                                                                                                                                                        |
| LIVE-03 | W2   | tdeck        | `src/t-deck/event_functions.cpp`                                                                                               | `mcParseInt()` with the TX-power range the console setter uses; field rejected and left unchanged on failure                             | `test_num_parse` cases `""`, `"abc"`, `"010"` = 10; source pin                                                                                                                                            |
| LIVE-04 | W3   | save         | `src/esp32/esp32_flash.cpp`, `src/nrf52/settings_store_nrf52.cpp`                                                              | Always-on `[SETST];save;fail;<reason>` on every failure path (NVS open/write/commit, encode overflow, file write, rename); nothing else  | `native_esp32_settings_nvs` / `native_esp32_flash_lifecycle` through the existing refusal hook (`esp32_flash.cpp:54`): forced failure prints the line; nRF52 counterpart in `native_nrf52_settings_paths` |
| LIVE-05 | W2   | auth         | `src/net_console.cpp`, `src/kiss_functions.cpp` (AppLink site done in `8b2ef2b6`, pin `tools/tests/test_applink_glue_pins.py`) | `if (!mcRandomFill(...))` refuse the login attempt; nonce buffer zero-initialised                                                        | Source pin: no `mcRandomFill(` call with an unused result left in `src/`                                                                                                                                  |
| LIVE-07 | W2   | serial       | `src/softser_functions.cpp`                                                                                                    | `SoftserRx` bounded buffer (W1) replaces `String tmp_data`; drop count in the log; 6 s wait unchanged                                    | `native_softser_rx` (W1): 10 kB of input, buffer stays at cap, drop count exact, `<0x..>` never split                                                                                                     |
| LIVE-08 | W2   | time         | `src/loop_functions.cpp` (`getUnixClock()`)                                                                                    | `struct tm t = {}; t.tm_isdst = 0;` and the offset through `mcUtcOffsetSeconds()` (W1), added signed                                     | `native_clock_valid` cases for the offset helper (-12 h, +14 h, 5.5 h); source pin for the zero-init                                                                                                      |
| LIVE-09 | W2   | time, tdeck  | `src/clock.cpp:560-569` (time), `src/t-deck/lv_obj_functions.cpp:5261-5268` (tdeck)                                            | Same zero-init and `tm_isdst = 0`                                                                                                        | Source pin (`native_clock_tick` gets a case if `clock.cpp` has a seam there)                                                                                                                              |
| LIVE-10 | W2   | tdeck        | `src/t-deck/lv_obj_functions.cpp:4464`                                                                                         | `(uint32_t)(millis() - lastsavePOSPersistence) < 30000`                                                                                  | Source pin plus the extended detector (LIVE-11) reporting 0                                                                                                                                               |
| LIVE-11 | W5   | orchestrator | `docs/code-quality-2.0.md:400`                                                                                                 | Detector also matches a digit before the operator; re-run, record the hit count                                                          | Old and new grep at the W1 base: old 0 hits, new at least the LIVE-10 hit                                                                                                                                 |
| LIVE-12 | W3   | clockpolicy  | 16 sites (W3 table)                                                                                                            | All sites call `mcClockYearValid(year, mcBuildYear(__DATE__))` (D2)                                                                      | `native_clock_valid` cases; source pin: no `node_date_year` comparison with a literal year left in `src/`                                                                                                 |
| LIVE-13 | W2   | time         | `src/loop_functions.cpp:2495`                                                                                                  | Initialise `nodetype` (default above)                                                                                                    | Source pin; display golden if one covers that page                                                                                                                                                        |
| LIVE-14 | W2   | drivers-a    | `src/t-deck-pro/bq27220.cpp:440-463`                                                                                           | Return the bus result; check every caller first (W0 list), callers that now see `false` keep the old value                               | Source pin; `t_deck_pro` build                                                                                                                                                                            |
| LIVE-15 | W2   | drivers-a    | `src/t5-epaper/t5epaper_main.cpp:315-336`                                                                                      | Return `false` and skip the success line when `touch.begin()` fails; confirm what the peripheral table does with `false` first           | Source pin; `t5_epaper` build                                                                                                                                                                             |
| LIVE-16 | W2   | drivers-b    | `src/nrf52/nrf_eth.cpp:418-430`                                                                                                | Sum the `Udp.write()` results, return `false` on a short write; check callers                                                            | Source pin; `wiscore_rak4631` build (has `HAS_NRF_ETH`)                                                                                                                                                   |
| LIVE-17 | W2   | drivers-b    | `src/extudp_functions.cpp:1337`                                                                                                | `#if defined(INSTRUMENT_ENABLED)` (or drop the guard if the line is meant always-on; read the comment and the commit that added it)      | Source pin; ELF string scan of an INSTRUMENT build for `[EXT] reg:`                                                                                                                                       |
| LIVE-18 | W2   | drivers-b    | `src/bme680.cpp:159`                                                                                                           | `isfinite()` and range check (-500..9000 m) before the cast; keep the previous value otherwise                                           | Pure helper if one exists for sensor clamps (W0), else source pin                                                                                                                                         |
| LIVE-19 | W2   | drivers-a    | `src/t-deck-pro/bq27220.cpp:96`                                                                                                | `memcmp(old_data, &buffer[2], 4)`; the `printf` operands through `memcpy` into `uint32_t`                                                | Source pin                                                                                                                                                                                                |
| SSCANF  | W4   | per W0 list  | per W0 list                                                                                                                    | Every outside-input `sscanf` checks the field count, writes the destination only on success, range-checks (`num_parse.h` or `cmdArgInt`) | One case per site in the parser's suite where a seam exists, else a source pin per file                                                                                                                   |

## AppLink follow-ups

| Id  | Wave | Writer    | Problem                                                                           | Cause                                                                                                                                                                                          | Fix                                                                                                                                                                                       | Regression test                                                              |
| --- | ---- | --------- | --------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------- |
| A1  | W2   | applink-b | Three text frames from the app in one TCP read: only the last goes on air         | `alConnRx` dispatches every frame of one read synchronously (`applink_conn.cpp:332` to `readPhoneCommand`); each `0xA0` overwrites `textbuff_phone` before the loop consumes `hasMsgFromPhone` | Engine stops dispatching while a phone text is pending; the unread rest stays in the existing rx buffer, the glue does not `recv` again until it is drained. No new RAM. BLE paths per D9 | Harness: 3 text frames in one read give 3 distinct messages in order         |
| A2  | W2   | applink-b | False lockout up to 60 s after 49.7 days without connection attempts              | Lockout entries are pruned only on a connection attempt; the `millis()` stamp wraps                                                                                                            | Prune expired entries from the AppLink poll about once a second                                                                                                                           | `test_applink_auth`: entry 2^32 - 30 s old does not lock                     |
| A3  | W2   | applink-b | `--applink off` sent over AppLink queues the `AL` JSON for the next owner         | `sendApplinkJson()` queues the reply while the requesting session closes                                                                                                                       | No queue when the requesting session is the one being closed (`command_functions.cpp`, function `sendApplinkJson` and its `--applink` caller only)                                        | Source pin plus a harness case                                               |
| A4  | W3   | applink-a | Replay is O(n^2): `bf_read_seq` scans the ring from the oldest cell on every call | No cursor                                                                                                                                                                                      | Seq/offset hint in `byte_fifo_t`, invalidated on pop and overwrite; signature unchanged; formal drift reviewed and accepted by the orchestrator                                           | `test_byte_fifo`: cursor hit, reset after overwrite, bytes equal to the scan |
| D10 | W2   | applink-b | Failure counter in the AppLink LIVE-05 log line                                   | W1 of the AppLink campaign                                                                                                                                                                     | Remove the counter (`src/esp32/applink_esp32.cpp`, `src/nrf52/applink_nrf52.cpp`)                                                                                                         | Glue pin updated                                                             |

## Waves

### W0: recon (orchestrator plus scouts, no writers)

Scouts (Haiku 5.5, low, read-only, one message):

- s1: callers of the four `bq27220` getters, of the T5 touch-init return and of `udpWriteRaw_nrf52()`; what each does
  on `false`. Also: does a pure clamp helper for sensor values exist (LIVE-18)?
- s2: all `sscanf` sites in `src/` except the three named ones (vendored code excluded): file:line, input source
  (external serial, network, BLE/phone, console, web, file, constant, own string), return checked or not. The
  outside-input rows with an unchecked return are the W4 work list.
- s4: every inbound phone path (ESP32 BLE, nRF52 BLE, AppLink ESP32 and nRF52): can two `0xA0` frames reach
  `readPhoneCommand()` before the loop consumes `hasMsgFromPhone`? file:line of the dispatch and of the consumer.
- s3: the LIVE-04 failure paths in `esp32_flash.cpp` and `nrf52_flash.cpp` (every early return and error branch of
  `save_settings()`), and the existing refusal hook and its tests.

The orchestrator turns s2 into the W4 ownership table: group sites by file, one writer per file group, no file shared
with another writer; `command_functions.cpp` sites go to one writer alone. Docs commit of this file.

### W1: building blocks (parallel, new headers and native suites only)

Pure headers, no Arduino includes, each with its own native env (the orchestrator adds the env sections). No firmware
file is touched in this wave.

| Writer | Owns                                              | Delivers                                                                                                                                                                                                                                                                                                                |
| ------ | ------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| parse  | `src/num_parse.h`, `test/test_num_parse/`         | `struct McDateTime { int16_t y; uint8_t mo, d, h, mi, s; };` `bool mcParseCompactDateTime(const char *s, size_t n, McDateTime *out);` (`YYYYMMDDhhmmss`) and `bool mcParseDotDateTime(const char *s, size_t n, McDateTime *out);` (`d.m.yyyy h:m:s`); full range check incl. days per month; `out` untouched on failure |
| clock  | new `src/clock_valid.h`, `test/test_clock_valid/` | `constexpr int mcBuildYear(const char *date)` (from `__DATE__`), `inline bool mcClockYearValid(int year, int floor_year)`, `inline int32_t mcUtcOffsetSeconds(float hours)` (rounded, clamped to -12..+14 h, NaN gives 0)                                                                                               |
| serbuf | new `src/softser_rx.h`, `test/test_softser_rx/`   | `SOFTSER_RX_CAP 256`; `struct SoftserRx { char buf[SOFTSER_RX_CAP]; size_t len; uint32_t dropped; bool done; };` `void softserRxReset(SoftserRx *);` `void softserRxPush(SoftserRx *, uint8_t b);` (NUL ends the line, non-printable as `<0x..>` only if all six chars fit, otherwise counted as dropped)               |

- Every suite red before its header exists (the compile failure counts as the red run for a new header; the new
  `num_parse.h` cases must fail on the old header).
- Gate: `--changed`. No advisor (pure headers with tests; say so in the wave report). Commit.

### W2: point fixes (parallel, six writers)

| Writer    | Owns                                                                                                                                                                                                                                                                                                                               | Items                                                    |
| --------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------- |
| serial    | `src/softser_functions.cpp`, `src/rtc_functions.cpp`                                                                                                                                                                                                                                                                               | LIVE-01, -02, -07                                        |
| tdeck     | `src/t-deck/event_functions.cpp`, `src/t-deck/lv_obj_functions.cpp`                                                                                                                                                                                                                                                                | LIVE-03, -09 (T-Deck site), -10, -12 (site `:5296` only) |
| time      | `src/loop_functions.cpp`, `src/clock.cpp`                                                                                                                                                                                                                                                                                          | LIVE-08, -09 (clock site), -13                           |
| auth      | `src/net_console.cpp`, `src/kiss_functions.cpp`                                                                                                                                                                                                                                                                                    | LIVE-05                                                  |
| applink-b | `src/applink_conn.{h,cpp}`, `src/applink_auth.h`, `src/esp32/applink_esp32.cpp`, `src/nrf52/applink_nrf52.cpp`, `src/command_functions.cpp` (`sendApplinkJson` and its caller only), `src/phone_commands.cpp` (D9 only), `test/test_applink_{auth,conn}/`, `test/test_ble_phone_harness/`, `tools/tests/test_applink_glue_pins.py` | A1, A2, A3, D10                                          |
| drivers-a | `src/t-deck-pro/bq27220.cpp`, `src/t5-epaper/t5epaper_main.cpp`                                                                                                                                                                                                                                                                    | LIVE-14, -15, -19                                        |
| drivers-b | `src/nrf52/nrf_eth.cpp`, `src/extudp_functions.cpp`, `src/bme680.cpp`                                                                                                                                                                                                                                                              | LIVE-16, -17, -18                                        |

- Source-pin suites: each writer owns `test/test_live_haz_<writer>/`; the orchestrator adds the env sections at the
  gate.
- Any s2 `sscanf` row that falls in a W2 file goes to that file's W2 writer, not to W4.
- Gate: `--changed`, plus builds `t_deck`, `t_deck_pro`, `t5_epaper` (not in the standard five board links). Advisor
  pass. Commit.

### W3: settings log line and clock policy (parallel, two writers)

| Writer      | Owns                                                                                                                                                                                                                                                                                                                               | Items             |
| ----------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ----------------- |
| save        | `src/esp32/esp32_flash.cpp`, `src/nrf52/nrf52_flash.cpp`, their settings suites                                                                                                                                                                                                                                                    | LIVE-04           |
| applink-a   | `src/byte_fifo.{h,cpp}`, `test/test_byte_fifo/`, the ring initialisers in `src/loop_functions.cpp`                                                                                                                                                                                                                                 | A4                |
| clockpolicy | `src/command_functions.cpp` (site `:8078` only), `src/mh_phone.cpp`, `src/lora_functions.cpp`, `src/topo_ui.cpp`, `src/t-deck-pro/ui_deckpro.cpp`, `src/web_functions/web_functions.cpp`, `src/esp32/fw_update_net.cpp`, `src/esp32/rm_au_esp32.cpp`, `src/esp32/esp32_main.cpp`, `src/nrf52/nrf52_main.cpp`, `src/rm_runtime.cpp` | LIVE-12, 15 sites |

- `fw_update.h:638` documents the old threshold in a comment: `clockpolicy` updates the comment, read-only otherwise.
- AU tests (`native_fw_tls_time`, the AU schedule suites) must stay green: the auto-update gate is one of the sites.
- Behaviour change to state in the commit: the seven sites at "after 2023" (auto-update, RTC refresh, remote
  management) and the nine at 2025 now use the build year.
- Gate: `--changed`, plus `t_deck_pro`. Advisor pass (auto-update and RTC refresh timing). Commit.

### W4: outside-input `sscanf` sweep (writers per the W0 list)

- Ownership table written in W0 from s2: one writer per file group, about 25 min of work each; a group that is larger
  gets split.
- Fix shape per site: check the field count, write the destination only on success, range-check; reuse `num_parse.h`
  (`mcParseInt`, `mcParseDec3`, the W1 date parsers) or `cmdArgInt` from `command_setters.h`. No new parser without a
  shared-module request.
- `command_functions.cpp` sites: one writer, alone in that file.
- Gate: `--changed`, plus the board builds of every touched platform-specific file. Advisor pass. Commit.

### W5: bench, detector, docs (orchestrator, serialized)

- Bench (load `/bench` first; INSTRUMENT builds on DK5EN-1/-14/-90/-92 only; baseline on the W1 commit):
  - Settings: setters still work and print no `[SETST];save;fail` line on ESP32 and RAK.
  - nRF52 net console and KISS login: 20 logins in a row succeed (no false refusals).
  - A1: DK5EN-90 sends 3 text frames in one write as DMs to DK5EN-1: 3 on air, 3 received; full-history replay still
    exact.
  - Clock: `--info` time and the RTC refresh on a node with RTC, after a reboot; auto-update check still runs.
- LIVE-11: fix the detector regex in `docs/code-quality-2.0.md:400`, re-run, record the count.
- Docs: audit doc gets a status column (fixed in `<commit>`), defect catalogue rows, `BACKLOG.md` (close LIVE-HAZ-01,
  add the follow-up rows below), `RESUME.md`.

### W6: close

- Full host gate `tools/regression.sh --stage 1,2` and the extra builds `t_deck`, `t_deck_pro`, `t5_epaper`.
- `/fable-review` of the campaign diff (W1 base to HEAD).

## Briefs: what every writer gets

- Exclusive file set from the wave table; everything else read-only. No git commands, no worktrees, no whole-repo
  formatter, no flashing, no serial port, no network transmission.
- The W1 signatures above, with the header to include.
- Locate with `grep -n`, then read a line range; `command_functions.cpp` and `lv_obj_functions.cpp` are over 5,000
  lines.
- Own native env through `piolock.sh`, compile first (`pio test -e native_<x> --without-testing`), then run. No board
  build, no `regression.sh`.
- Report at most 15 lines: files, before/after test output line, deviations, open questions, shared-module requests.

## Agents, cost and time (estimates)

| Wave | Agents                                           | Model and effort                           | Wall-clock             | Cost     |
| ---- | ------------------------------------------------ | ------------------------------------------ | ---------------------- | -------- |
| W0   | 3 scouts                                         | Haiku 5.5, low                             | 10 min                 | under $1 |
| W1   | 3 implementers                                   | Sonnet 5.5, medium                         | 25 min + gate          | $6-10    |
| W2   | 6 implementers, 1 advisor                        | Sonnet 5.5 medium; advisor Opus 5.5 medium | 30 min + gate + 15 min | $20-30   |
| W3   | 2 implementers, 1 advisor                        | as W2                                      | 30 min + gate + 15 min | $10-15   |
| W4   | per W0 list (estimate 3-5), 1 advisor            | as W2                                      | 30 min + gate + 15 min | $15-25   |
| W5   | orchestrator                                     | Opus 5.5, medium                           | 1-2 h (bench)          | $5-10    |
| W6   | `/fable-review` (Sonnet finders, Opus verifiers) | per skill                                  | 30 min + 6 min gate    | $10-20   |

AppLink follow-ups add $12-20 (applink-b in W2, applink-a in W3). Total about $80-130 and 6-8 hours including gates, without rework rounds. W4 is the uncertain one until s2 is in.

## Follow-up backlog rows this campaign creates (W5)

- LIVE-06 I2C: timeout, checked reads, the 16 bus teardown pairs, lock, stuck-SDA recovery (D1).
- Non-blocking soft-serial reader (D5).
- Hardening gaps: missing warning flags (`-Wundef` first, it would have caught LIVE-17), JSON `overflowed()` checks,
  `commandAction` size (D7).
- Census leads to verify: T-Deck SD outside the SPI2 lock, 40 undefined guard macros, `gmtime`/`localtime` static
  buffers, UBSan coverage, `atoi` in `rm_exec_write.cpp:224`, `atof` in `web_coord.h:15` (D7).
- Upstream port of the fixes in upstream code (D8).
