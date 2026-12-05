# Live hazards found by the source census (2026-12-05)

**Outcome:** 19 open hazards in the firmware source, each re-read in the code at `f09c1263`
(`fork-dev`, 2026-12-05). None is fixed here. Backlog row: `LIVE-HAZ-01`.

- **Origin:** side product of the failure-pattern review that extended the audit checklist. Seven
  read-only census passes over `src/` reported candidate sites; every site below was then opened
  and confirmed by hand. Six further census claims were already fixed and are listed at the end.
- **What "confirmed" means:** the code is as described at the named line. Reachability and field
  impact are judged from the code only. Nothing was built, run or measured for this report.
- **Not included:** recorded exceptions (the maintainer-accepted `{MCP}` password check, open BLE),
  and vendored third-party code under `src/`.
- **Rule for the fix sweep:** every fix gets a regression test that fails before and passes after;
  re-verify the line numbers first, they move.

## Summary

| Id      | Severity | Class                  | Site                                                                 | One line                                                                   | Status                          |
| ------- | -------- | ---------------------- | -------------------------------------------------------------------- | -------------------------------------------------------------------------- | ------------------------------- |
| LIVE-01 | Medium   | Uninitialised, parse   | `src/softser_functions.cpp:96`                                       | Node clock set from stack garbage when the serial time line does not parse | Fixed W2 `a639fb76`             |
| LIVE-02 | Medium   | Uninitialised, parse   | `src/rtc_functions.cpp:90`                                           | RTC written from stack garbage on a malformed date string                  | Fixed W2 `a639fb76`             |
| LIVE-03 | Medium   | Uninitialised, parse   | `src/t-deck/event_functions.cpp:696`                                 | T-Deck setup page stores an unparsed TX power                              | Fixed W2 `a639fb76`             |
| LIVE-04 | Medium   | Silent failure         | `src/esp32/esp32_flash.cpp:746`, `src/nrf52/nrf52_flash.cpp:739`     | A failed settings write is never seen by any of about 240 callers          | Fixed W3 `a763b73b`             |
| LIVE-05 | Medium   | Security, ignored bool | `src/net_console.cpp:191`, `src/kiss_functions.cpp:595`              | Auth nonce used although the random source reported failure (nRF52)        | Fixed W2 `a639fb76`             |
| LIVE-06 | Medium   | Bus                    | `src/bmx280.cpp:60-65`, all `Wire` users                             | I2C has no timeout, no lock, no recovery; a NACK is read as data 0xFF      | Deferred, BACKLOG `LIVE-I2C-01` |
| LIVE-07 | Medium   | Blocking, heap         | `src/softser_functions.cpp:227-272`                                  | Serial reader holds the loop up to 6 s and grows a String without a cap    | Fixed W2 `a639fb76`             |
| LIVE-08 | Medium   | Time, undefined        | `src/loop_functions.cpp:999-1013`                                    | `tm_isdst` never set before `mktime`; negative UTC offset cast to unsigned | Fixed W2 `a639fb76`             |
| LIVE-09 | Low      | Time                   | `src/clock.cpp:560-569`, `src/t-deck/lv_obj_functions.cpp:5261-5268` | Two more `mktime` calls on a `struct tm` with `tm_isdst` unset             | Fixed W2 `a639fb76`             |
| LIVE-10 | Low      | Time, wrap             | `src/t-deck/lv_obj_functions.cpp:4464`                               | Position persistence to SD stops for up to 49.7 days after the millis wrap | Fixed W2 `a639fb76`             |
| LIVE-11 | Low      | Instrument             | `docs/code-quality-2.0.md:400`                                       | The millis-wrap detector cannot see LIVE-10 and reports 0 hits             | Fixed W4 `3b5107c1`             |
| LIVE-12 | Low      | Time                   | 16 sites, list below                                                 | "Clock is valid" uses two different year thresholds (2024 and 2025)        | Fixed W3 `a763b73b`             |
| LIVE-13 | Low      | Uninitialised          | `src/loop_functions.cpp:2495`                                        | `nodetype[5]` is printed and never assigned                                | Fixed W2 `a639fb76`             |
| LIVE-14 | Low      | Always-true return     | `src/t-deck-pro/bq27220.cpp:440-463`                                 | Four fuel-gauge getters return `true` whatever the bus did                 | Fixed W2 `a639fb76`             |
| LIVE-15 | Low      | Always-true return     | `src/t5-epaper/t5epaper_main.cpp:315-336`                            | Touch init logs "Failed", then "success", and returns `true`               | Fixed W2 `a639fb76`             |
| LIVE-16 | Low      | Always-true return     | `src/nrf52/nrf_eth.cpp:418-430`                                      | `udpWriteRaw_nrf52` returns `true` and ignores `Udp.write`                 | Fixed W2 `a639fb76`             |
| LIVE-17 | Low      | Guard typo             | `src/extudp_functions.cpp:1337`                                      | `#if defined(INSTRUMENT)` names a macro nobody defines                     | Fixed W2 `a639fb76`             |
| LIVE-18 | Low      | Numeric, undefined     | `src/bme680.cpp:159`                                                 | Altitude float assigned to `int` with no finite or range check             | Fixed W2 `a639fb76`             |
| LIVE-19 | Low      | Unaligned access       | `src/t-deck-pro/bq27220.cpp:96`                                      | 32-bit read through a cast at `buffer[2]`                                  | Fixed W2 `a639fb76`             |

## Details

### LIVE-01 to LIVE-03: `sscanf` targets left unset, then used

- **LIVE-01:** `softser_functions.cpp:85-99` declares `year` to `second` without initialisers,
  ignores the `sscanf` return value and passes all six to `MyClock.setCurrentTime()`. A short or
  malformed line from the external serial device sets the node clock from stack bytes.
- **LIVE-02:** `rtc_functions.cpp:88-92` does the same with six `int` and writes them to the RTC
  (`rtc.adjust`).
- **LIVE-03:** `t-deck/event_functions.cpp:695-699`: `int iNewPower; sscanf(cNew, "%i", &iNewPower);`
  then `node_power = iNewPower`. An empty or non-numeric field stores garbage; `%i` also reads
  `010` as 8 and `0x10` as 16.
- **Fix shape:** check the field count, write the destination only on success, range-check after
  the parse. The console path already has `cmdArgInt`; use it or `num_parse.h`.
- **Same class, not re-checked site by site:** the census counted 43 of 79 `sscanf` sites that
  discard the return value (`grep -rnE '^\s*sscanf' src`).

### LIVE-04: the settings write result reaches nobody

- ESP32 `save_settings()` returns `void`; the nRF52 version returns a `boolean` that no caller
  reads. `grep -rnE '\bsave_settings\(\)\s*;' src` gives 239 call sites.
- Effect: NVS full, a failed rename or an encode overflow leaves the old value on flash while the
  console, the web page and the phone report the setting as saved.
- **Fix shape:** return a status on both platforms, make the command reply depend on it, print one
  always-on `[SETST];save;...` line on failure.

### LIVE-05: auth nonce without a checked random source

- `mcRandomFill()` returns `bool`. The nRF52 implementation (`src/nrf52/hw_random_nrf52.cpp`)
  gives up after 200 ms with the SoftDevice enabled and returns `false` with the buffer only
  partly filled.
- Callers that ignore the result: `net_console.cpp:191` (the `nonce[16]` there is an uninitialised
  stack array), `kiss_functions.cpp:595`, `esp32/applink_esp32.cpp:322` (ESP32 only, where the
  function always returns `true`).
- Effect on nRF52: a challenge built from stack bytes or from the previous nonce. The web login
  path passes the function into `webAuthIssueNonce` and is not affected.
- **Fix shape:** refuse the login attempt when the fill fails, and count it.

### LIVE-06: I2C without timeout, lock or recovery

- 64 `Wire` calls (`begin`, `setClock`, `beginTransmission`, `requestFrom`, `endTransmission`) in
  `src/`, and no `setTimeOut`/`setWireTimeout` anywhere. No I2C mutex exists. Safety rests on the
  convention that only the loop task touches `Wire`.
- `bmx280.cpp:60-65` `readRegister()`: `endTransmission(false)`, `requestFrom`, `return Wire.read()`
  with no result checked. On a NACK `Wire.read()` returns -1, which becomes 0xFF and is calibrated
  as a reading.
- 16 `Wire.end(); Wire.begin(...)` pairs in sensor and RTC drivers (`bmx280` 4, `rtc_functions` 4,
  `aht20` 2, `bmp390` 2, `sht21` 2, `i2c_scanner` 2) tear the shared bus down around single reads.
- **Fix shape:** one bus header with a timeout, a lock that spans a whole transaction, checked
  transaction results and a stuck-SDA recovery; state the single-owner rule there if it is kept.

### LIVE-07: serial reader blocks and allocates without a bound

- `softser_functions.cpp:227-272`: `while(bgrun)` runs until a NUL byte arrives or 6000 ms pass.
  It runs in the loop task: `loopSOFTSER()` (called at `esp32_main.cpp:4831`, `:4849`,
  `nrf52_main.cpp:2051`) calls `sendSOFTSER()` (`:114`), which waits `delay(500)` (`:310`) and then
  calls `getSOFTSER()` (`:320`).
- Inside, every byte is appended to the `String tmp_data`; a non-printable byte becomes six
  characters (`<0x..>`). There is no length cap, so the external device decides the heap use.
- **Fix shape:** fixed buffer with a drop counter, and a per-pass byte budget instead of a 6 s
  loop.

### LIVE-08 and LIVE-09: wall-clock conversion

- `loop_functions.cpp:999-1012` `getUnixClock()`: `struct tm timeinfo;` is not zeroed and
  `tm_isdst` is never assigned before `mktime()`. `grep -rn tm_isdst src` has 0 hits. The same in
  `clock.cpp:560-569` and `t-deck/lv_obj_functions.cpp:5261-5268`.
- `loop_functions.cpp:1013`: `(unsigned long)(meshcom_settings.node_utcoff * 3600.0)`. A negative
  offset converted to an unsigned type is undefined behaviour.
- **Fix shape:** `struct tm t = {};` plus `t.tm_isdst = 0` (or -1) at all three sites; compute the
  offset as `int32_t` and add it signed.

### LIVE-10 and LIVE-11: one wrap-unsafe timer and a detector that misses it

- `t-deck/lv_obj_functions.cpp:4464`: `if(lastsavePOSPersistence + 30000 > millis()) return;`.
  After the 49.7-day wrap `millis()` is small and the stored stamp is large, so the function
  returns on every call until `millis()` catches up.
- `docs/code-quality-2.0.md:400` documents a detector grep with "0 hits since 2026-09-02". Its
  pattern needs a letter, underscore or `)` in front of the comparison operator, so a literal
  (`+ 30000 > millis()`) escapes. It still prints 0 hits today.
- **Fix shape:** `(uint32_t)(millis() - lastsavePOSPersistence) < 30000`; extend the detector to
  digits in front of the operator and re-run it.

### LIVE-12: two thresholds for "the clock is valid"

- `node_date_year > 2023` (valid from 2024) at 6 sites and `< 2024` at 1: `esp32_main.cpp:4633`,
  `:4690`, `:4717`, `fw_update_net.cpp:2372`, `rm_au_esp32.cpp:61`, `nrf52_main.cpp:1589`,
  `rm_runtime.cpp:463`.
- `>= 2025` or `< 2025` at 9 sites: `mh_phone.cpp:69`, `lora_functions.cpp:744`,
  `command_functions.cpp:8078`, `topo_ui.cpp:82`, `:200`, `:222`, `t-deck-pro/ui_deckpro.cpp:1267`,
  `t-deck/lv_obj_functions.cpp:5296`, `web_functions/web_functions.cpp:1734`.
- **Fix shape:** one `clockValid()` predicate with a build-date floor.

### LIVE-13: uninitialised display field

- `loop_functions.cpp:2495` `char nodetype[5];` has no writer in the function. It is printed with
  `%-1.1s` at `:2529` and `:2531`. cppcheck reported it earlier (`uninitvar`).

### LIVE-14 to LIVE-16: status functions that cannot fail

- `bq27220.cpp:440-463`: `getControlStatus`, `getBatteryStatus`, `getOperationStatus` and
  `getGaugingStatus` end in an unconditional `return true`.
- `t5epaper_main.cpp:315-336`: when `touch.begin()` fails the function prints "Failed to find
  GT911", then prints "Init GT911 Sensor success!" and returns `true` into the peripheral table.
- `nrf_eth.cpp:418-430`: `udpWriteRaw_nrf52()` writes byte by byte, ignores every `Udp.write()`
  result and returns `true`.

### LIVE-17 to LIVE-19

- **LIVE-17:** `extudp_functions.cpp:1337` tests `defined(INSTRUMENT)`. No build flag and no
  header defines that name (the project macro is `INSTRUMENT_ENABLED`), so the always-on branch of
  `regLog()` is dead and the line appears only with `bLORADEBUG`.
- **LIVE-18:** `bme680.cpp:159`: `int bme_alt = bme.readAltitude(...)`. A pressure read of 0 gives
  a non-finite altitude, and converting that to `int` is undefined.
- **LIVE-19:** `bq27220.cpp:96`: `*(uint32_t*)&(old_data[0]) != *(uint32_t*)&(buffer[2])`. The read
  at `buffer[2]` is unaligned and breaks strict aliasing. ESP32-S3 tolerates the load; use
  `memcmp`.

## Hardening gaps (verified counts, not single defects)

- **Warning flags absent from `platformio.ini`:** `-Wconversion`, `-Wsign-conversion`, `-Wshadow`,
  `-Wundef`, `-Wcast-align`, `-Wduplicated-cond`, `-Wlogical-op`, `-Wdouble-promotion`,
  `-Wfloat-equal`, `-ftrivial-auto-var-init`, `-fstack-protector` (0 hits each).
  `-Wno-missing-field-initializers` is set. `-Wundef` would have reported LIVE-17.
- **JSON overflow never tested:** `overflowed()` has 0 uses; 9 files build or parse JSON
  documents.
- **Structure:** `commandAction` spans `command_functions.cpp:1161-9420` (8,260 lines);
  `loop_functions_extern.h` declares 290 externs; about 280 delay sites, 51 of them `delay(100)`.

## Census observations not re-verified

Treat these as leads. They come from the census rows in
[`audit/research-20261205/`](audit/research-20261205/README.md).

- T-Deck SD card calls that the census reports as running outside the SPI2 lock (22 `SD.` call
  sites in `src/t-deck`; the lock itself was not located in this pass).
- 40 guard macros tested in `src/` and defined nowhere in the repo
  (`audit/research-20261205/macro-never-defined.txt`; a framework or library may define some).
- `gmtime`/`localtime` static buffers at `web_functions.cpp` and `time_functions.cpp`.
- UBSan runs in 32 of 157 native environments and in no board environment.
- `atoi` on remote-management arguments (`rm_exec_write.cpp:224`) accepts `""` and `5x`.
- `atof` without an end pointer in `web_functions/web_coord.h:15`.

## Census claims that were already fixed

Checked at `f09c1263` and dropped: `--postime 0` clamp (`prodClampPostime` returns 0 for the
default), the `--ptime` fallback of 30 hours, the `if(!bGATEWAY)` guard inside the nRF52 gateway
handler, the nRF52 MAN country validation in ESP32 units, the discarded `bme.begin()` result, and
the `e->code = LV_EVENT_CLICKED` assignment.
