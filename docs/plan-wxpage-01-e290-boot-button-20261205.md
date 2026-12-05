# WXPAGE-01: weather page on the E290 BOOT button - implementation plan

**Status:** planned 2026-12-05, not started. Run with `/orchestrate-waves`. Backlog row `WXPAGE-01`.
**Source:** [upstream discussion #1253](https://github.com/icssw-org/MeshCom-Firmware/discussions/1253) (SP2ONG,
Heltec Vision Master E290, BME280). Code facts checked against `fork-dev` `07ee1fd0`.

## 1. Goal

On the Heltec Vision Master E290, a press of the BOOT button (GPIO 0) shows the weather page. A second press or a
timeout returns to the normal page. TRACK stays off, nothing goes on air. Other boards are unchanged.

## 2. Decisions

Settled in the thread (2026-11-21 to 2026-11-23):

| Id  | Decision                                                                                                               |
| --- | ---------------------------------------------------------------------------------------------------------------------- |
| S1  | E290 only, BOOT button (GPIO 0). Single-button boards later, not in this plan.                                         |
| S2  | Back to the normal page on a second press or after about 30 s. Two e-paper refreshes per look.                         |
| S3  | Nothing goes on air; the page reads values the node already has.                                                       |
| S4  | If GPIO 0 is in use by another pin function (analog input on its default pin), BOOT stays off and the console says so. |
| S5  | Target build `vision-master-e290` (Kurt: `-otp` was only a test). Build `-otp` as well, it must not break.             |

Defaults set by the plan; the operator confirms or changes them before wave 1:

| Id  | Question                                    | Default                                                                                                                             |
| --- | ------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------- |
| D1  | No weather sensor active, BOOT pressed      | Show the page with "no sensor" so the press is visibly registered                                                                   |
| D2  | Values while the page is shown              | Snapshot at the press, no redraw while shown (e-paper, S2)                                                                          |
| D3  | Display off (`--display off`), BOOT pressed | Ignore, console line; the main button already wakes the display                                                                     |
| D4  | Timeout                                     | 30 s, compile-time constant `WX_BTN_HOLD_S`                                                                                         |
| D5  | Test build for SP2ONG                       | Fork release via `/release-firmware` (web flasher on Pages), not a local build (`MC_AU_DEV_CHANNEL=1` points it at our dev channel) |

## 3. Code facts

| Fact                                                                                                                                                                                                                               | Where                                                                                                     |
| ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------- |
| Weather page exists: TEMP, HUM, QFE, QNH, ALT from `meshcom_settings.node_*`; E290 ASCII "degC" handled                                                                                                                            | `sendDisplayWX()`, `src/loop_functions.cpp:2204`                                                          |
| Drawn only inside the TRACK branch, alternating with the track page via `iDisplayChange > 10`                                                                                                                                      | `loop_functions.cpp:2904` (non-`WP_DISP` path)                                                            |
| `iDisplayChange` advances only for `bBMEON \|\| bBMPON` (BME680, AHT20, SHT21, BMP390, LPS33 never reach the page in TRACK)                                                                                                        | `loop_functions.cpp:2760`                                                                                 |
| The E290 is **not** `WP_DISP` (that is Wireless Paper and E213); it runs the general display path                                                                                                                                  | `src/configuration_global.h:229`                                                                          |
| `sendDisplayTime()` runs once per second on that path and owns the button-page hold (`pageHold`)                                                                                                                                   | `loop_functions.cpp:2272`                                                                                 |
| Model for a held full page: T114 GPS page (`t114GpsPageActive/Open/Update/Close`, closed in `sendDisplayTime()`)                                                                                                                   | `src/nrf52/t114_gps_page.*`, `loop_functions.cpp:2286`                                                    |
| One OneButton instance `btn` on `iButtonPin` (E290: GPIO 21, `INPUT`, active low), ticked in the main loop                                                                                                                         | `src/onebutton_functions.cpp:480-505`, `src/esp32/esp32_main.cpp:3704`                                    |
| E290 pins: `BUTTON_PIN 21`, `ANALOG_PIN 0`                                                                                                                                                                                         | `variants/vision-master-e290/configuration.h:79-82`                                                       |
| Effective pin of a function, setting 0 = board default, but a board default of 0 is reported as -1; the analog code itself drives `ANALOG_PIN` (GPIO 0 on the E290) when unset, so the gate uses `wxAnalogPinInUse()` (advisor A1) | `pinBoardEffective()`, `src/pin_board.cpp:531-535`; `initAnalogPin()`, `src/loop_functions.cpp:3701-3711` |
| Pin functions `PIN_FN_ONEWIRE, BUTTON, ANALOG, WIND`; user GPIO outputs refuse pins in use                                                                                                                                         | `src/pin_policy.h:16`, `src/gpio_control.h:4`                                                             |
| E290 e-paper full-refresh rule (TRACK page partial only)                                                                                                                                                                           | `e290FullRefreshDue()`, `loop_functions.cpp:1411`                                                         |
| Analog check is switchable at runtime (`--analog check on`), so the GPIO 0 test must run per press, not only at boot                                                                                                               | `bAnalogCheck`, `esp32_main.cpp:1800`                                                                     |
| Gate builds only `heltec_wifi_lora_32_V3` and `ttgo_tbeam` for ESP32; the E290 envs must be built explicitly                                                                                                                       | `tools/regression.sh:228`                                                                                 |
| No E290 on the bench; hardware proof only on SP2ONG's node                                                                                                                                                                         | thread, `tools/bench/fleet.json`                                                                          |

## 4. Design

- **Pure logic in a header** `src/wx_btn_page.h` (native-testable, no Arduino includes), two functions:
  - `wxBtnGate(...)`: may BOOT act now? Inputs: board has the feature, display off, analog check on, effective analog
    pin, effective button pin, effective 1-Wire and wind pins. Returns an enum (`WXB_OK`, `WXB_OFF_DISPLAY`,
    `WXB_PIN_CLASH`, ...) so the console line can name the reason.
  - `wxBtnStep(state, event, now_ms)`: state machine `IDLE -> SHOWN -> IDLE`; events `PRESS`, `TICK`; `SHOWN` ends on
    `PRESS` or `now - opened >= WX_BTN_HOLD_S * 1000` (wrap-safe unsigned subtraction). Output: `OPEN`, `CLOSE`,
    `NONE`.
- **Second OneButton instance** `btnWx` in `onebutton_functions.cpp`, only `#if defined(BOARD_E290)`, pin
  `WX_BUTTON_PIN` (defined as 0 in the E290 `configuration.h`), `INPUT_PULLUP`, active low, `attachClick` only.
  Ticked next to `btn.tick()`. Not tied to `bButtonCheck` (`--button off` concerns the main button).
- **Page open/close** in `loop_functions.cpp`: `wxBtnPageOpen()` takes the snapshot by calling `sendDisplayWX()` once
  (bypassing the `iDisplayChange` rotation); `sendDisplayTime()` calls the state machine with `TICK` and on `CLOSE`
  restores the normal view with `sendDisplayHead(true)`, like the T114 GPS page. While `SHOWN`, the clock line and
  the TRACK page drawing are suppressed (same mechanism as `pageHold`), otherwise the next track redraw overwrites the
  page.
- **No sensor (D1):** `sendDisplayWX()` gets a branch printing "no sensor" when none of the weather sensor flags is on.
- **Console:** one `[WXB]` line per press with the outcome (opened, closed, refused + reason). No new command, no new
  setting, no change to the settings layout.
- **Out of scope:** single-button boards, the `iDisplayChange` sensor list (fact row 3; separate backlog row if
  wanted), any wire-format or web change.

## 5. Waves

File ownership is exclusive per wave. One `pio` process at a time (`piolock.sh`).

### W0 - operator, before coding

- Confirm or change D1-D5.
- Post a short status note in #1253 (answers received, build planned, test build follows).

### W1 - pure logic and tests (one writer)

| Owner | Files                                                                                                                                                                                                                                                                                   |
| ----- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| W1-A  | `src/wx_btn_page.h` (new), `test/test_wx_btn_page/test_wx_btn_page.cpp` (new), `platformio.ini` (new env `native_wx_btn_page` only), `test/golden/native/variant-ini-effective.json` (regenerated with `python3 test/golden/variant_ini_effective.py --generate`, precedent `d516b02b`) |

Brief: implement section 4 "pure logic". Tests at least: gate OK on defaults with analog off; refused with analog on
and analog pin unset (default 0) or set to 0; allowed with analog on another pin; refused when button, 1-Wire or wind
pin is 0; refused with display off (D3); press opens, second press closes; timeout closes at exactly
`WX_BTN_HOLD_S`, not one tick earlier; `millis()` wrap during `SHOWN`; press while `SHOWN` after timeout tick.
Gate: `pio test -e native_wx_btn_page` through the lock, then `tools/regression.sh --changed`.

### W2 - firmware integration (one writer, after W1 is committed)

| Owner | Files                                                                                                                                                                                                                     |
| ----- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| W2-A  | `src/onebutton_functions.cpp`, `src/onebutton_functions.h`, `src/esp32/esp32_main.cpp` (tick and init lines only), `src/loop_functions.cpp`, `src/loop_functions_extern.h`, `variants/vision-master-e290/configuration.h` |

Brief: section 4 bullets 2-5, every change inside `#if defined(BOARD_E290)` except the "no sensor" branch in
`sendDisplayWX()` (all boards, D1). One-line hooks in the regular sources, logic in the W1 header. `vision-master-e290-otp` uses the same variant directory (`-I variants/vision-master-e290`), so the pin define
covers both envs.
Gate: `pio run -e vision-master-e290` and `pio run -e vision-master-e290-otp` (logs to `tools/bench/runs/harness/`),
compare RAM/flash against the previous commit, then `tools/regression.sh --changed`.

### W3 - docs and full gate (orchestrator)

- `python3 tools/suite_map.py --write` (new suite), `docs/test-suite-map.md` if the env needs a line.
- BACKLOG `WXPAGE-01` status, `docs/RESUME.md`, this plan's status line.
- Full host gate `tools/regression.sh --stage 1,2` (end of campaign).
- Advisor review of the W2 diff before commit (`/fable-review`): pin-clash logic, page suppression while shown, no
  effect on non-E290 builds.

### W4 - hardware proof on SP2ONG's node (after a release, D5)

- Release via `/release-firmware`; post in #1253 with the `vision-master-e290` asset or web flasher link.
- Ask for: photo of the weather page; serial log of: one press and wait 30 s, two presses, a press with
  `--display off`, a press after `--analog check on` (expected: refused, reason in the log), then `--analog check off`.
- Result into this plan and the backlog row; then `/submit-pr` for upstream.

## 6. Acceptance

- Native suite green, both E290 envs build, full host gate green, advisor finds no blocking issue.
- Non-E290 builds: no behaviour change except the "no sensor" line on the weather page.
- SP2ONG confirms: page opens on BOOT, closes on second press and after about 30 s, TRACK stays off, nothing sent
  (no position beacon in his log at the press).

## 7. Risks

| Risk                                                              | Handling                                                            |
| ----------------------------------------------------------------- | ------------------------------------------------------------------- |
| Holding BOOT during a reset enters the ESP32 download mode        | Only at reset; note it in the release text                          |
| Track or clock redraw overwrites the page while shown             | Suppression while `SHOWN` (W2), covered by the W4 log               |
| No local hardware: display layout and refresh unverified until W4 | Page drawing is existing code; only the trigger is new              |
| GPIO 0 claimed later by another function at runtime               | Gate runs per press, not only at boot (section 3, analog check row) |
