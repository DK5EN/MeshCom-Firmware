# NOTIFY-01: DM and emergency alert on buzzer and LED - implementation plan

**Status:** planned 2026-12-05, not started. **Revised 2026-12-05 (section 0): unification with the T114 beeper
(`--beep`, upstream #1347) replaces the separate `--notify` design; sections 2 and 4 hold only where section 0
does not override them.** Run with `/orchestrate-waves` after WXPAGE-01. Backlog row `NOTIFY-01`.
**Source:** [upstream discussion #1254](https://github.com/icssw-org/MeshCom-Firmware/discussions/1254) (SP2ONG,
Heltec Vision Master E290). Code facts checked against `fork-dev` `a41102a2`.

## 0. Revision 2026-12-05: one beeper for all boards (operator decision)

Operator: "die große Vereinigung, nicht alles neu erfinden". NOTIFY-01 is no longer a separate `--notify` feature.
DH1FR's T114 beeper (`src/nrf52/t114_beep.cpp`, upstream #1347) is split and reused on every board.

| Layer                                  | Content                                                                                                                                                                                            | Source                                  |
| -------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | --------------------------------------- |
| Common core, all boards, host-testable | Step sequencer (hz, ms; non-blocking, ticked from the main loop), patterns msg, group, pos, start, wake, sleep, Morse of the callsign, switch `--beep` (`node_beep`)                               | DH1FR's code; tones and Morse unchanged |
| Alarm layer in the core                | Repeat a pattern until a single click or a timeout; LED follows the tone; one emergency group                                                                                                      | New (the remainder of NOTIFY-01)        |
| Output T114 (nRF52)                    | HwPWM on `PIN_BEEPER`, antiphase with `PIN_BEEPER2`                                                                                                                                                | DH1FR's code unchanged                  |
| Output ESP32 (not T-Deck)              | LEDC tone on a user-chosen pin, polarity setting; LED on a second user pin                                                                                                                         | New, small                              |
| Output T-Deck (operator: option B)     | Events map to the existing audio path (`audio_play_file_or_cw()`, sound file or CW); `--mute` stays; tones stay the T-Deck's own                                                                   | Existing `esp32_audio.cpp`              |
| Trigger                                | One site for all boards: today's T114 hook in the message display path (`loop_functions.cpp:3259`); the T-Deck trigger in `msg_focus_and_alert()` (`t-deck/lv_obj_functions.cpp:4858`) moves to it | Existing                                |

- Function names become neutral (`beepMsg()` instead of `t114BeepMsg()`); T114 behaviour stays byte-for-byte the same
  in timing and pitch. The PR text credits DH1FR's module.
- `node_beep` already exists on every board (flash, settings schema, BLE `BEEP` key in SN1): no new layout for the
  master switch.
- Out of scope stays: RAK4631, T-Echo and other nRF52 boards without a beeper (no GPIO control), remote management
  `pins`, an emergency message type on the air.
- The defaults D1-D10 of section 2 are replaced by V1-V12, confirmed by the operator 2026-12-05: see
  [campaign-bulk-pr-01-20261205.md](campaign-bulk-pr-01-20261205.md) decision 12. Section 2 D2/D3 (own tone and
  pattern) are void.

## 1. Goal

When a new DM to the node's own callsign arrives, or a message to one configured "emergency" group, the node drives
a buzzer (tone) and/or an LED on GPIOs the user chooses. A single click on the main user button clears the alert and
does nothing else; a timeout ends it by itself. ESP32 boards; first user is SP2ONG's E290.

## 2. Decisions

Settled in the thread (2026-11-21 to 2026-12-05):

| Id  | Decision                                                                                                              |
| --- | --------------------------------------------------------------------------------------------------------------------- |
| S1  | Trigger: DM to own callsign; optionally one configured group number as emergency stand-in. Other groups never.        |
| S2  | Every new DM alerts once (the node has no "read" state from the app).                                                 |
| S3  | Buzzer driven with a tone signal: works for passive and active buzzers.                                               |
| S4  | Polarity setting (idle level). SP2ONG's module is marked "低电平触发" (active low, PNP): idle **high**.               |
| S5  | Pins are settings, chosen from the free-pin list (`--gpio list`); refused if the board or another function uses them. |
| S6  | Dismiss: single click on the main button (E290: GPIO 21) clears the alert and does nothing else.                      |
| S7  | Timeout ends the alert, so an unattended node stays quiet.                                                            |
| S8  | E290 has no board LED: an LED is its own GPIO, optional.                                                              |
| S9  | One test build for SP2ONG together with WXPAGE-01.                                                                    |

Defaults set by the plan; the operator confirms or changes them before wave 1:

| Id  | Question                                  | Default                                                                                                                                                                                                                                                                                                                                             |
| --- | ----------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| D1  | Master switch                             | `--notify off` by default; on: DM trigger on, emergency group 0 (none)                                                                                                                                                                                                                                                                              |
| D2  | Tone                                      | 2700 Hz square wave, 50 % duty                                                                                                                                                                                                                                                                                                                      |
| D3  | Pattern                                   | DM: 150 ms on, 850 ms off. Emergency: 3 x (100 ms on, 100 ms off), 400 ms pause. LED follows the buzzer                                                                                                                                                                                                                                             |
| D4  | Timeout                                   | 60 s, setting 10..3600 s                                                                                                                                                                                                                                                                                                                            |
| D5  | Polarity default                          | Active high (NPN low side, the common case); SP2ONG sets active low                                                                                                                                                                                                                                                                                 |
| D6  | New trigger during an active alert        | Restarts the timeout; emergency pattern wins over DM                                                                                                                                                                                                                                                                                                |
| D7  | DMs via UDP gateway or store-node release | Alert too: a DM is a DM, whatever the path                                                                                                                                                                                                                                                                                                          |
| D8  | Settings surface                          | Console commands and web setup page. Persisted, **not exported** in the settings backup (precedent WX-01 wind pin and `--gpiocontrol`: a backup restored on another board must not drive a pin there). Not in the BLE app registers (BLE-SN-01 budget is already over), not in remote management `pins` (its reply is a fixed four-function string) |
| D9  | Extra commands                            | `--notify test` (one alert cycle, local only) and `--notify clear`                                                                                                                                                                                                                                                                                  |
| D10 | Boards                                    | All ESP32 boards (pins are settings). nRF52: not built (no GPIO control there), commands answer "not on this board"                                                                                                                                                                                                                                 |

## 3. Code facts

| Fact                                                                                                                      | Where                                                                                                                                                     |
| ------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Dedup verdict per received frame (`rx_is_new`, `rx_dup`, `rx_pn_repeat`)                                                  | `src/lora_functions.cpp:1218-1232`, `src/dedup_functions.cpp:24`                                                                                          |
| DM to own callsign, shown and sent to the phone: with `{NNN` ack, and without                                             | `lora_functions.cpp:2095`, `:2114` (`queueDisplayText`)                                                                                                   |
| Remote-management DMs are taken out before display (`rmTryQueue`): must not alert                                         | `lora_functions.cpp:2089`, `:2112`                                                                                                                        |
| Pong is a DM-like display path: must not alert                                                                            | `lora_functions.cpp:1937`                                                                                                                                 |
| A DM retry by the sender with the same id is shown again (40 s retry): alert needs its own msg-id memory                  | comment at `lora_functions.cpp:2080`                                                                                                                      |
| Group / broadcast text shown: `"*"` or `CheckOwnGroup(destination_call)`                                                  | `lora_functions.cpp:2251`, `src/aprs_functions.cpp:93`                                                                                                    |
| UDP gateway DM gate (`bDmDedupNew && !bStoConsumed && !bRmConsumed && bForNode`)                                          | `src/udp_frame.cpp:556`                                                                                                                                   |
| Shared phone sink `addBLEOutBuffer()` also carries ACKs and echoes: not a hook                                            | `src/loop_functions.cpp:1019`                                                                                                                             |
| `singleClick()`: debug print, T5 early return, then T114 display wake at `:46-52`                                         | `src/onebutton_functions.cpp:37`                                                                                                                          |
| Toggle table for on/off commands; wind pin command with pin validation                                                    | `src/command_functions.cpp:740-765`, `:605-607`                                                                                                           |
| ESP32-only settings block (pattern: WX-01 `node_wx_flags`, `node_wind_pin`)                                               | `src/meshcom_settings.h:227-250`                                                                                                                          |
| NVS pin settings mapped to pin functions (repair at load)                                                                 | `src/esp32/esp32_flash.cpp:330`, `src/esp32/esp32_main.cpp:2127`                                                                                          |
| Pin functions enum, input-only rule, short names                                                                          | `src/pin_policy.h:16`, `:150`, `:186`                                                                                                                     |
| `PIN_FN_COUNT` users                                                                                                      | `pin_board.cpp`, `pin_policy.h`, `pin_assign_json.h`, `gpio_control.*`, `web_functions/web_functions.cpp`, `test/test_pin_status`, `test/test_pin_policy` |
| Pins page JSON: fixed key order, always `PIN_FN_COUNT` entries                                                            | `src/pin_assign_json.h:6`, `:85-88`                                                                                                                       |
| `--gpio` checks against the whole board context                                                                           | `src/gpio_control.cpp:24`, `:53`                                                                                                                          |
| Arduino-ESP32 2.0.17 (LEDC 2.x API: `ledcSetup`, `ledcAttachPin`, `ledcWriteTone`); LEDC channels 0/1 used by `SCREEN_BL` | `platformio.ini:155`, `loop_functions.cpp:1662`, `esp32_main.cpp:1537`                                                                                    |
| No emergency message type in the firmware (grep emergency/EMC/SOS: none)                                                  | -                                                                                                                                                         |
| No blink helper in `board_led.h`                                                                                          | `src/board_led.h`                                                                                                                                         |
| Native suite templates                                                                                                    | `[env:native_wx_pins]` `platformio.ini:2467`, `[env:native_pin_policy]` `:3268`                                                                           |
| E290 pins in use: 0 (BOOT, analog), 1-6 display, 7 battery, 8-14 LoRa, 18/46 Vext, 21 button, 38/39 I2C, 42-44 GPS        | `variants/vision-master-e290/configuration.h`, `docs/gpio-pin-map.md:114`                                                                                 |

### 3.1 Settings and pin-function plumbing (located 2026-12-05)

| Fact                                                                                                                                                                                             | Where                                                                                                                                                                                                                        |
| ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Persistence is schema-driven: NVS load/save walks the schema rows, no hand-written `putInt` per field                                                                                            | `src/esp32/esp32_flash.cpp:63-186`, `src/settings_schema.cpp`                                                                                                                                                                |
| Exported settings (backup JSON): `CFG_FIELD_LIST` and the ESP32 block of `CFG_FIELD_LIST_PLATFORM` (precedent `node_disrot`)                                                                     | `src/config_json.h:282-384`                                                                                                                                                                                                  |
| Persisted but not exported: `SETTINGS_PERSIST_WX(X)` in the ESP32 block (precedent `node_windpin`, `node_gpioctl`); row shape `X(key, type, member, lo, hi, esc)`, NVS key at most 15 characters | `src/settings_schema.h:137-151`                                                                                                                                                                                              |
| Static gate on both tables against the field triage (new fields come out UNCLASSIFIED, not as a violation; WX-01 and `node_gpioctl` did not touch the triage doc)                                | `test/golden/settings_schema_lint.py`, `docs/d1-04-settings-field-triage-20260912.md`                                                                                                                                        |
| Further settings suites that read the schema                                                                                                                                                     | `test/test_settings_members`, `test/test_esp32_settings_nvs`, `test/test_esp32_flash_lifecycle`, `test/test_settings_migration`, `test/test_nrf52_settings_paths`, `test/test_command_setters`, `tools/settings_fixtures.py` |
| Pin repair at load: a table of (key, field, `PinFunc`)                                                                                                                                           | `src/esp32/esp32_flash.cpp:325-330`                                                                                                                                                                                          |
| `PIN_FN_COUNT` loops: Pins page availability and JSON                                                                                                                                            | `src/web_functions/web_functions.cpp:1332`, `:4211-4221`                                                                                                                                                                     |
| Per-function switches with explicit cases (need the two new cases)                                                                                                                               | `pinAssignParam()` `src/pin_assign_json.h:80`, `pinFuncName()` `src/pin_policy.h:182`, `storedPin()` `src/rm_exec_write.cpp:143` (default case is enough)                                                                    |
| Tests looping over `PIN_FN_COUNT` (grow automatically; check their expectations)                                                                                                                 | `test/test_pin_policy/test_pin_policy.cpp:129`, `:196`, `:204`; `test/test_pin_status/test_main.cpp:387`, `:541`                                                                                                             |
| Pins page JS: labels per function id, owner names                                                                                                                                                | `src/web_functions/web/mc.js:331`, `:374`, `:388`; test fixture `tools/webgui_pins_test.js:80-83`                                                                                                                            |
| JS and CSS ship as gzip blobs: after any `mc.js` change regenerate, the gate checks it                                                                                                           | `python3 tools/gen_web_assets.py` (`--check` in the gate), `src/web_functions/web_assets.h`                                                                                                                                  |
| Remote management `pins`: explicit four-function reply `ow= btn= an= wind=` (26 chars), documented wire format                                                                                   | `src/rm_format.h:356`, `src/rm_exec_read.cpp:478-495`, `docs/rm1-commands.md:347`, `tools/tests/remote_cmd_vectors.json`                                                                                                     |
| A new native env in `platformio.ini` changes the effective-config golden; regenerate it                                                                                                          | `python3 test/golden/variant_ini_effective.py --generate` (through the pio lock), `test/golden/native/variant-ini-effective.json` (precedent `d516b02b`)                                                                     |
| Setup page params and their documentation, web diff goldens                                                                                                                                      | `src/web_functions/web_setup.cpp`, `src/web_functions/Web-API_documentation.txt`, `test/test_web_diff/golden/` (precedent `js-247-set-windpin.txt`)                                                                          |
| Toggle and setter suites for console commands                                                                                                                                                    | `test/test_command_toggles`, `test/test_command_setters`, `test/test_num_parse`                                                                                                                                              |

## 4. Design

- **Pure logic** `src/notify_alert.h` (header-only, no Arduino):
  - `notifyClassify(...)`: from destination, own call, emergency group, master/DM switches and a small msg-id ring
    (last 8 ids) -> `NTF_NONE | NTF_DM | NTF_EMC`. Duplicate ids return `NTF_NONE`.
  - `notifyStep(state, event, now_ms)`: events `TRIGGER(kind)`, `CLEAR`, `TICK`; holds kind, start, timeout;
    returns whether the alert is active and the logical output (on/off) for the current pattern phase, wrap-safe.
  - `notifyPinLevel(on, active_low)`: logical -> pin level; idle = not active.
- **Driver** `src/esp32/notify_esp32.cpp/.h`: LEDC on a free channel (not 0/1), `ledcWriteTone(ch, 2700)` /
  `ledcWrite(ch, 0)` with the idle level applied by detaching and `digitalWrite`; LED by `digitalWrite`. Called once
  per loop pass (`notifyLoop()`), no `delay()`.
- **Hooks** (one line each): DM sites `lora_functions.cpp:2095`/`:2114` after `rmTryQueue` declined; group site
  `:2251` when the group equals the emergency group; `udp_frame.cpp:556`; `singleClick()` first statement
  `if (notifyClearIfActive()) return;`.
- **Pins:** `PIN_FN_BUZZER` and `PIN_FN_NLED` join `PinFunc`, so the pin policy, `--gpio` and the Pins page see them as
  claimed. Both output functions: never input-only pins.
- **Settings** (ESP32 members in `meshcom_settings.h`, rows in `SETTINGS_PERSIST_WX` of `settings_schema.h`, D8):
  `node_ntf_flags` (NVS `node_ntfflags`, bit0 master, bit1 DM, bit2 active-low), `node_ntf_emc_grp` (`node_ntfemc`),
  `node_ntf_buz_pin` (`node_ntfbuz`, 0 = none), `node_ntf_led_pin` (`node_ntfled`, 0 = none), `node_ntf_timeout`
  (`node_ntftmo`, 10..3600). No row in `config_json.h`.
- **Commands:** `--notify on|off`, `--notify dm on|off`, `--notify emc <group|0>`, `--notify buzzer <gpio|0>`,
  `--notify led <gpio|0>`, `--notify polarity high|low`, `--notify timeout <s>`, `--notify test`, `--notify clear`;
  `--info` shows one line. Console prefix `[NTF]`.
- **Out of scope:** nRF52, BLE app registers, remote management `pins`, settings backup export, quiet hours, group alerts beyond the one emergency group, an MeshCom
  emergency message type.

## 5. Waves

File ownership is exclusive per wave. One `pio` process at a time (`piolock.sh`). An advisor review gates every
wave commit.

### W0 - operator

- Confirm or change D1-D10.
- WXPAGE-01 is done first (S9).

### W1 - logic, pin functions, settings (two writers in parallel)

| Owner | Files                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                   |
| ----- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| W1-A  | `src/notify_alert.h` (new), `test/test_notify_alert/` (new), `platformio.ini` (new env `native_notify_alert` only), `test/golden/native/variant-ini-effective.json` (regenerated)                                                                                                                                                                                                                                                                                                                                                                                                                                                                       |
| W1-B  | `src/pin_policy.h`, `src/pin_board.cpp`, `src/pin_board.h`, `src/pin_assign_json.h`, `src/gpio_control.*`, `src/rm_exec_write.cpp` (switch case only), `src/meshcom_settings.h`, `src/settings_schema.h`, `src/esp32/esp32_flash.cpp` (pin repair table), `src/web_functions/web_functions.cpp` (Pins JSON only), `src/web_functions/web/mc.js` (Pins labels), `src/web_functions/web_assets.h` (regenerated), `tools/webgui_pins_test.js`, `test/test_pin_policy/`, `test/test_pin_status/`, `test/test_wx_pins/`, `test/test_settings_members/`, `test/test_esp32_settings_nvs/`, `test/test_command_setters/` (only if a settings expectation fails) |

- W1-A tests: DM to own call alerts, other DM not; same id twice alerts once (retry); emergency group alerts with EMC
  kind, other groups not, group 0 = off; master off silences all; timeout ends exactly at the limit; clear ends at
  once; new trigger restarts the timeout; EMC overrides DM; pattern phases for both kinds; polarity mapping and idle
  level; `millis()` wrap.
- W1-B: new pin functions (output only) with load repair and refusal (board pins, other functions, `--gpio`), Pins
  JSON and page labels with the two new functions (regenerate `web_assets.h`), five persist-only settings, nRF52 builds
  unaffected, remote management `pins` reply unchanged. Run `test/golden/settings_schema_lint.py` and report the new
  UNCLASSIFIED rows.
- Gate: both native envs, `node tools/webgui_pins_test.js`, `python3 tools/gen_web_assets.py --check`,
  `tools/regression.sh --changed`.

### W2 - driver, hooks, commands, web (two writers in parallel, after W1 is committed)

| Owner | Files                                                                                                                                                                                         |
| ----- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| W2-A  | `src/esp32/notify_esp32.cpp/.h` (new), `src/lora_functions.cpp` (hooks), `src/udp_frame.cpp` (hook), `src/onebutton_functions.cpp` (clear), `src/esp32/esp32_main.cpp` (`notifyLoop()`, init) |
| W2-B  | `src/command_functions.cpp` (commands, help, `--info`), `src/web_functions/web_setup.cpp` (setup rows), `src/web_functions/web_functions.cpp` (setup page elements)                           |

- Interface between W2-A and W2-B: only the W1-A header and the settings; W2-B calls `notifyTest()` /
  `notifyClear()` declared in `notify_esp32.h`, which W2-A writes first (stub in the brief).
- Gate: `pio run` for `vision-master-e290`, `heltec_wifi_lora_32_V3`, `ttgo_tbeam`, one nRF52 env (compile only),
  RAM/flash against the previous commit, `tools/regression.sh --changed`.

### W3 - docs and full gate (orchestrator)

- `python3 tools/suite_map.py --write`, `docs/test-suite-map.md`, `docs/gpio-pin-map.md` (two new functions),
  command reference if one lists `--wind`-style commands, BACKLOG, RESUME, this plan's status.
- Full host gate `tools/regression.sh --stage 1,2`; `/fable-review` of the W1+W2 diff (hook placement, no alert on
  ACK/pong/RM/own echo, click consumption, pin refusal).

### W4 - bench (our hardware, Heltec V3)

- Load `/bench`, run `tools/bench/identity_guard.py`, TX power at most 2 dBm.
- One Heltec V3 bench node with an LED on a free pin (V3 free list: 2, 4, 5, 6), `--notify on`, `--notify led <pin>`.
- DM from another own bench node: alert starts, click clears; second DM: timeout ends it; same DM retried: one alert.
- Emergency group set to `9999`, text to group 9999: EMC pattern. Never broadcast.
- Optional: a passive buzzer module on the same node to hear the tone and check both polarities.

### W5 - SP2ONG's E290 (with WXPAGE-01)

- One release via `/release-firmware` with both features; post in #1253 and #1254.
- His setup: `--notify on`, `--notify buzzer <his pin>`, `--notify polarity low`, optional LED.
- Ask for: serial log of one DM alert cleared by click, one ending by timeout, and whether the tone is loud enough.

## 6. Acceptance

- Native suites and full host gate green; E290, V3, T-Beam and one nRF52 env build; advisor without blocking issue.
- With `--notify off` (default) no behaviour change on any board.
- Bench W4 passes all cases; SP2ONG confirms tone and dismiss on the E290.

## 7. Risks

| Risk                                                                 | Handling                                                                                        |
| -------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------- |
| Active-low module with the wrong polarity draws coil current at idle | Polarity is applied at boot before the pin becomes an output; release text and `--info` show it |
| `PinFunc` growth breaks the Pins page or its tests                   | W1-B owns all `PIN_FN_COUNT` users and the JS test                                              |
| Alert on things that are not new DMs (ACK, pong, RM command, retry)  | Hooks after `rmTryQueue`, own msg-id ring, tests in W1-A, advisor in W3                         |
| Click on the main button loses its normal function during an alert   | Intended (S6); only while the alert is active                                                   |
| LEDC channel collision on boards with a PWM backlight                | Fixed channel outside 0/1, checked per board in W2 build                                        |
