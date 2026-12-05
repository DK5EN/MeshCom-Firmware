# NOTIFY-01: one beeper for all boards, with DM and emergency alarm - implementation plan

**Status:** planned 2026-12-05, not started. Rewritten 2026-12-05 for the unified beeper (campaign
[BULK-PR-01](campaign-bulk-pr-01-20261205.md) decisions 10, 11, 12); the separate `--notify` design of the first draft
is void. Run with `/orchestrate-waves` after WXPAGE-01. Backlog row `NOTIFY-01`.
**Source:** [upstream discussion #1254](https://github.com/icssw-org/MeshCom-Firmware/discussions/1254) (SP2ONG,
Heltec Vision Master E290) and DH1FR's T114 beeper (upstream #1347, `src/nrf52/t114_beep.cpp`). Code facts checked
against `fork-dev` `83a251c0`.

**Operator decisions 2026-12-05 (campaign BULK-PR-01, rows 19 and 21):** the beeper master switch `BEEP` goes into the
new BLE register SN2 on every beeper board (on/off only); the emergency group counts as part of the `--setgrp` filter
(displayed and alarms), replacing "warn only".

## 1. Goal

One beeper for every board that has a sound output, built from DH1FR's T114 module instead of a second, separate
feature (operator: "die große Vereinigung, nicht alles neu erfinden").

- **Common core, all boards, host-testable:** DH1FR's step sequencer (hz/ms steps, non-blocking, ticked from the main
  loop), his patterns msg, group, pos, start, wake, sleep, the callsign (without SSID) in Morse, and the switch
  `--beep` (`meshcom_settings.node_beep`). Tones, timing and Morse stay exactly as on the T114 today.
- **Alarm layer in the core (new, the remainder of NOTIFY-01):** a DM to the own call or a text to one emergency
  group repeats its pattern until a single click on the main button or a timeout ends it; an optional LED follows the
  tone.
- **Outputs per board:** T114 HwPWM unchanged; every ESP32 board except the T-Deck drives an LEDC tone on a pin the
  user chooses, with a polarity setting; the T-Deck joins at the trigger only and keeps playing its sound file or CW.
- **First field user:** SP2ONG's E290 with an active-low buzzer module, in one fork test release together with
  WXPAGE-01.

## 2. Decisions

All settled by the operator on 2026-12-05 (campaign decisions 10-12); not reopened here.

### 2.1 Unification (decisions 10, 11)

| Id  | Decision                                                                                                                                                                                                                                          |
| --- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| U1  | No own `--notify` command family, no own tone or pattern: DH1FR's module becomes the common core; the first draft's D1-D10 and the `notify_alert.h` naming are void.                                                                              |
| U2  | Neutral function names (`beepMsg()` instead of `t114BeepMsg()` etc.). T114 timing and pitch unchanged byte for byte. `--beeptest <Hz> [ms]` stays.                                                                                                |
| U3  | T114 output unchanged: HwPWM on `PIN_BEEPER`, antiphase on `PIN_BEEPER2`.                                                                                                                                                                         |
| U4  | ESP32 output (every ESP32 board except T-Deck and T-Deck Plus): LEDC tone on a user pin with polarity; LED on a second user pin.                                                                                                                  |
| U5  | T-Deck and T-Deck Plus, option B: join at the trigger only. Their output keeps playing the sound file or CW through `audio_play_file_or_cw()`; `--mute` stays their switch. The trigger in `msg_focus_and_alert()` moves to the one trigger site. |
| U6  | One trigger site for all boards: today's T114 hook in `sendDisplayText()`.                                                                                                                                                                        |
| U7  | The core is a pure header with a native Unity env; its tests fail before the split and pass after it.                                                                                                                                             |
| U8  | Boards: T114, all ESP32 except the T-Deck (plays its file). No other nRF52 (RAK4631, T-Echo: no beeper, no GPIO control).                                                                                                                         |
| U9  | Buzzer and LED join `PinFunc`, so pin policy, `--gpio` and the Pins page treat their pins as claimed.                                                                                                                                             |
| U10 | The upstream PR text credits DH1FR's module. The operator may contact DH1FR before the PR (operator's action, not ours).                                                                                                                          |

### 2.2 Alarm and settings (decision 12, V1-V12)

| Id  | Decision                                                                                                                                                                                                                           |
| --- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| V1  | `--beep on/off`, default off.                                                                                                                                                                                                      |
| V2  | ESP32 buzzer pin `--beep pin <gpio>`, default none (0). `--beep on` with neither a buzzer nor an LED pin set says so.                                                                                                              |
| V3  | `--beep pol high/low`, default high. SP2ONG's module is marked "低电平触发" (active low): he sets `low`, idle level then high.                                                                                                     |
| V4  | `--beep alarm on/off`, default off: with alarm off every board sounds as the T114 does today.                                                                                                                                      |
| V5  | The alarm only for a DM to the own call and for the emergency group; group, message and position stay single tones.                                                                                                                |
| V6  | Alarm pattern DM: sender callsign in Morse, 3 s pause, repeat. Emergency: 3 x (100 ms on, 100 ms off), 400 ms pause, repeat.                                                                                                       |
| V7  | Timeout 60 s, `--beep time 10..3600`.                                                                                                                                                                                              |
| V8  | A single click on the main button only ends the alarm: first statement of `singleClick()`; on the T114 that click must not also wake the display.                                                                                  |
| V9  | A new trigger restarts the timeout; emergency wins over DM.                                                                                                                                                                        |
| V10 | `--beep led <gpio>`, default none; the LED follows the tone, for single tones too.                                                                                                                                                 |
| V11 | `--beep emgrp <n>`, default 0 = none.                                                                                                                                                                                              |
| V12 | Console and web setup. Pin, LED and polarity are persisted but not exported in the settings backup (precedent `node_windpin`, `node_gpioctl` in `SETTINGS_PERSIST_WX`); not in the BLE registers, not in remote management `pins`. |
| K1  | Kept: `--beep test` (one alarm cycle, local), `--beep clear`.                                                                                                                                                                      |
| K2  | DMs via UDP gateway or released by a store node alarm too.                                                                                                                                                                         |
| K3  | Dedup by msg-id: a sender retry does not re-alarm. Remote-management DMs and pongs never alarm.                                                                                                                                    |

### 2.3 Choices made by this plan (inside the decisions)

| Id  | Choice                                                                                                                                                                                                                                                  |
| --- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| P1  | `node_beep` is already persisted but not exported (`SETTINGS_PERSIST_ONLY_LIST`), so the whole family stays out of the backup: alarm, time and emergency group join it in the common list; pin, LED, polarity go to `SETTINGS_PERSIST_WX` (ESP32 only). |
| P2  | Pin 0 means "none" for buzzer and LED (wind-pin precedent); GPIO 0 cannot be chosen.                                                                                                                                                                    |
| P3  | A set buzzer or LED pin is claimed whenever it is set, not only while `--beep on`: the user has wired something there, and `--gpio` must not drive it. (Wind claims only while `--wind on`; the difference is deliberate.)                              |
| P4  | On the T-Deck the `--beep` family is not offered; the commands answer that the T-Deck plays its sound file and `--mute` is its switch. Its sound therefore does not depend on `node_beep` (default off), so T-Deck users hear no change.                |
| P5  | All alarm and single-tone pitches come from the core (DH1FR's 3400 Hz for Morse and the emergency pattern). An active buzzer ignores the pitch.                                                                                                         |
| P6  | The ESP32 BLE key `BEEP` is not added: SN1 has no room on ESP32 (section 3, BLE row). The switch reaches ESP32 users through console and web; an app key waits for the BLE-SN-01 register (decision 6).                                                 |
| P7  | `--beep emgrp <n>` warns when the node's group filter (`--setgrp`) is set and does not contain `n`: such a group text is never displayed, so it can never trigger (section 3, group row). The display gate itself is not widened.                       |

## 3. Code facts

### 3.1 The T114 beeper today (DH1FR, upstream #1347)

| Fact                                                                                                                                                                             | Where                                                                                             |
| -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------- |
| Whole module compiled for `BOARD_HELTEC_T114` only; API `t114BeepTick/Tone/Wake/Start/Sleep/Msg/Group/Pos/Morse`                                                                 | `src/nrf52/t114_beep.h:9-22`                                                                      |
| Sequencer state: `BeepStep {hz, ms}`, `MAX_STEPS 128` (uint8 count), one running sequence, a request while one runs is ignored                                                   | `src/nrf52/t114_beep.cpp:19-29`, `:124`, `:134`                                                   |
| Hardware layer: `pwmOff()`/`pwmOn()`, HwPWM2 ownership token, 1 MHz counter, 50 % duty, `PIN_BEEPER2` inverted (antiphase), idle LOW on both pins                                | `t114_beep.cpp:31-72`                                                                             |
| Tick: wrap-safe `(uint32_t)(millis() - g_start) < g_dur`                                                                                                                         | `t114_beep.cpp:102-120`                                                                           |
| Patterns: wake 2600/150, 0/50, 3400/150; start 3000/200, 3400/200; sleep reversed and **blocking** (System OFF follows); msg 3400/120; group 3400/30, 0/50, 3400/30; pos 3400/30 | `t114_beep.cpp:132-208`                                                                           |
| Morse: 3400 Hz, unit 50 ms, dash 3 units, element gap 1, letter gap 3; A-Z, 0-9, `/`; stops at `-` (SSID left out)                                                               | `t114_beep.cpp:17-18`, `:210-247`                                                                 |
| Pins: `PIN_BEEPER 45`, `PIN_BEEPER2 47`                                                                                                                                          | `variants/heltec_t114/configuration.h:61`, `:63`                                                  |
| Boot tones on the first loop pass (wake if RESETREAS GPIO/VBUS, else start), tick once per pass                                                                                  | `src/nrf52/nrf52_main.cpp:2664-2680`                                                              |
| Sleep tones before deep sleep                                                                                                                                                    | `src/nrf52/nrf52_sleep.cpp:57-60`                                                                 |
| Trigger: DM to own call -> Morse of the sender, `CheckGroup()` -> group, else msg; inside the T114 guard                                                                         | `src/loop_functions.cpp:3257-3267` (include `:1903`)                                              |
| Position tone in `sendDisplayPosition()`                                                                                                                                         | `loop_functions.cpp:3688`                                                                         |
| `--beep on/off` and `--beeptest <Hz> [ms]` (100..8000 Hz, 1..2000 ms), T114 only                                                                                                 | `src/command_functions.cpp:4835-4869` (include `:10`), help `:1923`                               |
| `--info` line `...BEEP`, T114 only                                                                                                                                               | `command_functions.cpp:8720-8722`                                                                 |
| `[PERSIST];sound;beep` read-back, every board                                                                                                                                    | `command_functions.cpp:6810`, alias `test/golden/persist_readback_lint.py:77`                     |
| BLE `BEEP` key in SN1, **T114 only**; the SN1 budget test pins that guard (ESP32 has no room)                                                                                    | `command_functions.cpp:9291-9293`, `test/test_command_setters/test_command_setters.cpp:2576-2579` |
| `node_beep` member on every board; schema row in the common persist-only list                                                                                                    | `src/meshcom_settings.h:180`, `src/settings_schema.h:119-120`                                     |

### 3.2 Trigger path

| Fact                                                                                                                                                                                            | Where                                                                                                                                         |
| ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------- |
| `sendDisplayText()` is the one sink of every displayed text: RF via the deferred display slot (ESP32 and nRF52), UDP gateway direct                                                             | `loop_functions.cpp:2977`; `src/esp32/esp32_main.cpp:2886-2902`, `src/nrf52/nrf52_main.cpp:1655`; `src/udp_frame.cpp:388`, `:393`, `:534-537` |
| Inside it, `{ping}`, `{pong}`, `{MCP}`, `{SET}`, `{CET}` return before the trigger; so pongs never reach it                                                                                     | `loop_functions.cpp:2989-3230`                                                                                                                |
| Re-entry guard `bSetDisplay` and `--msgwake` decision precede the trigger (the beep sounds with `--msgwake off` too)                                                                            | `loop_functions.cpp:3240-3254`                                                                                                                |
| T-Deck: `tdeck_add_MSG(aprsmsg, true)` later in the same function; its `msg_focus_and_alert(true)` wakes, focuses and queues `audio_play_file_or_cw(node_audio_msg, 12, 'r')`                   | `loop_functions.cpp:3490`; `src/t-deck/lv_obj_functions.cpp:4825-4860`, `:5108`, `:5149`                                                      |
| Own sent messages reach the T-Deck view with `bWithAudio = false`                                                                                                                               | `loop_functions.cpp:5436`                                                                                                                     |
| `audio_play_file_or_cw()` returns at once when `node_mute`; `esp32_audio.cpp` is T-Deck and T-Deck Plus only (the T-Deck Pro has no audio and counts as an ordinary ESP32 board here)           | `src/esp32/esp32_audio.cpp:11`, `:141-155`                                                                                                    |
| Remote-management DMs are consumed before display: RF `rmTryQueue`, UDP `rmRxTryQueue`                                                                                                          | `src/lora_functions.cpp:2089`, `:2112`; `udp_frame.cpp:529-532`                                                                               |
| DM with `{NNN`: second dedup layer `dmDedupCheck` keyed on (call, NNN, payload), 60 min, 16 slots, runs before display, so a sender retry (also an XOR PN retry with a new msg-id) is not shown | `lora_functions.cpp:2050-2066`, `src/dm_dedup.h:32-33`                                                                                        |
| A DM without `{NNN` passes only the msg-id ring (`is_new_packet`)                                                                                                                               | `lora_functions.cpp:1218-1232`, `:2108-2115`, `src/dedup_functions.cpp:24`                                                                    |
| UDP DM gate `iAckPos <= 0 && bDmDedupNew && !bStoConsumed && !bRmConsumed && bForNode`                                                                                                          | `udp_frame.cpp:534`                                                                                                                           |
| Group text is displayed only for `"*"` or `CheckOwnGroup()`; with a group filter set, a group outside the filter is never displayed                                                             | `lora_functions.cpp:2249-2251`, `src/aprs_functions.cpp:93-132`                                                                               |
| The deferred display slot holds one message: two texts in one loop pass display (and trigger) only the last (existing behaviour)                                                                | `esp32_main.cpp:2888-2898`                                                                                                                    |
| Shared phone sink `addBLEOutBuffer()` also carries ACKs and echoes: not a trigger                                                                                                               | `loop_functions.cpp:1019`                                                                                                                     |
| No emergency message type in the firmware (grep emergency/SOS in `src/`: none)                                                                                                                  | -                                                                                                                                             |

### 3.3 Button, loop, sleep

| Fact                                                                                        | Where                                                                         |
| ------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------- |
| `singleClick()`: debug print, T5 early return, then the T114 display wake (`bDisplayIsOff`) | `src/onebutton_functions.cpp:37-60`                                           |
| ESP32 main loop; ESP32 deep sleep entry; wake cause decoding                                | `esp32_main.cpp:3650`; `src/esp32/esp32_sleep.cpp:191`; `esp32_main.cpp:1420` |
| ESP32 setup (pin repair, wind init pattern)                                                 | `esp32_main.cpp:1472`, `:2122-2135`                                           |

### 3.4 Settings and pin-function plumbing

| Fact                                                                                                                                                            | Where                                                                                                                                                                                                                        |
| --------------------------------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| ESP32-only members block (pattern WX-01 `node_wx_flags`, `node_wind_pin`; `node_gpioctl`)                                                                       | `src/meshcom_settings.h:228-250`                                                                                                                                                                                             |
| Persistence is schema-driven on both platforms: ESP32 NVS walk; nRF52 keyed store (`settingsStoreLoad/Save`), so new rows need no struct-layout migration       | `src/esp32/esp32_flash.cpp:63-186`, `src/settings_schema.cpp`; `src/nrf52/nrf52_flash.cpp:539`, `:711`                                                                                                                       |
| Common persist-only list (both platforms, holds `node_beep`)                                                                                                    | `settings_schema.h:101-121`                                                                                                                                                                                                  |
| ESP32 persisted, not exported: `SETTINGS_PERSIST_WX(X)`, row `X(key, type, member, lo, hi, esc)`, NVS key at most 15 characters                                 | `settings_schema.h:137-151`                                                                                                                                                                                                  |
| Exported settings: `CFG_FIELD_LIST` and the ESP32 block of `CFG_FIELD_LIST_PLATFORM` (no beeper row)                                                            | `src/config_json.h:258-391`                                                                                                                                                                                                  |
| Every persist-only row needs a `[PERSIST]` read-back field (lint)                                                                                               | `test/golden/persist_readback_lint.py`                                                                                                                                                                                       |
| Schema lint against the field triage (new rows come out UNCLASSIFIED, not as a violation; `node_beep` already does)                                             | `test/golden/settings_schema_lint.py`, `docs/d1-04-settings-field-triage-20260912.md`                                                                                                                                        |
| Further settings suites that read the schema                                                                                                                    | `test/test_settings_members`, `test/test_esp32_settings_nvs`, `test/test_esp32_flash_lifecycle`, `test/test_settings_migration`, `test/test_nrf52_settings_paths`, `test/test_command_setters`, `tools/settings_fixtures.py` |
| `PinFunc` enum; input-only rule (only analog and button allowed, so new output functions are refused there without a change); short names                       | `src/pin_policy.h:16`, `:150`, `:182-189`                                                                                                                                                                                    |
| Board side: per-function default, stored value, effective pin, claimed mask (wind claims only while `bWINDON`), BOARD_LED claimed                               | `src/pin_board.cpp:16`, `:514-554`, `:571-582`                                                                                                                                                                               |
| Pin repair at load: table (key, field, `PinFunc`)                                                                                                               | `esp32_flash.cpp:325-331`                                                                                                                                                                                                    |
| `--gpio` checks against `pinBoardContext(PIN_FN_COUNT)`, so new claimed functions are honoured without an edit                                                  | `src/gpio_control.cpp:24`, `:53`                                                                                                                                                                                             |
| Pins JSON: fixed key order, `PIN_FN_COUNT` entries; per-function param switch                                                                                   | `src/pin_assign_json.h:6`, `:81-88`, `:151-159`                                                                                                                                                                              |
| `PIN_FN_COUNT` loops on the web side (nav button, Pins JSON)                                                                                                    | `src/web_functions/web_functions.cpp:1332`, `:4211-4221`                                                                                                                                                                     |
| Remote management: `storedPin()` default case covers new functions; `pins` read and write name four functions explicitly, reply 26 chars; stays unchanged (V12) | `src/rm_exec_write.cpp:143-160`, `:173-195`; `src/rm_exec_read.cpp:478-495`; `src/rm_format.h:356`; `docs/rm1-commands.md:349`                                                                                               |
| Tests looping over `PIN_FN_COUNT` (grow automatically; check expectations)                                                                                      | `test/test_pin_policy/test_pin_policy.cpp:129`, `:196`, `:204`; `test/test_pin_status/test_main.cpp:387`, `:541`                                                                                                             |
| Pins page JS: labels and owner names per function id; JS test fixture                                                                                           | `src/web_functions/web/mc.js:331`, `:374`, `:388`; `tools/webgui_pins_test.js:80-83`                                                                                                                                         |
| JS/CSS ship as gzip blobs: regenerate after any `mc.js` change, the gate checks it                                                                              | `python3 tools/gen_web_assets.py` (`--check`), `src/web_functions/web_assets.h`                                                                                                                                              |
| Setup page param precedent `windpin`, API doc, web diff goldens                                                                                                 | `src/web_functions/web_setup.cpp:555-563`, `:1053`; `src/web_functions/Web-API_documentation.txt:335`; `test/test_web_diff/golden/js-247-set-windpin.txt`                                                                    |
| Toggle table (`--wind on/off` rows) and wind post-hook refusing an unset or forbidden pin                                                                       | `command_functions.cpp:668`, `:766-767`, `:606-607`                                                                                                                                                                          |
| Arduino-ESP32 2.0.17, LEDC 2.x API (`ledcSetup`, `ledcAttachPin`, `ledcWriteTone`); the only LEDC user in `src/` is `SCREEN_BL` on channels 0 and 1             | `platformio.ini:155`; `loop_functions.cpp:1662`, `:1931-2237`; `esp32_main.cpp:1537-1538`                                                                                                                                    |
| No ESP32 variant defines a buzzer pin; only the T114 has `PIN_BEEPER`                                                                                           | `variants/` (grep BUZZER/BEEPER)                                                                                                                                                                                             |
| Native suite templates; a new native env changes the effective-config golden                                                                                    | `[env:native_wx_pins]` `platformio.ini:2467`, `[env:native_pin_policy]` `:3268`; `python3 test/golden/variant_ini_effective.py --generate` (through the pio lock), `test/golden/native/variant-ini-effective.json`           |
| E290 pins in use: 0 (BOOT, analog), 1-6 display, 7 battery, 8-14 LoRa, 18/46 Vext, 21 button, 38/39 I2C, 42-44 GPS; no LED                                      | `variants/vision-master-e290/configuration.h`, `docs/gpio-pin-map.md:114`                                                                                                                                                    |
| Heltec V3 free-pin candidates 2, 4, 5, 6                                                                                                                        | `docs/gpio-pin-map.md:315`                                                                                                                                                                                                   |

## 4. Design

### 4.1 Layers and files

| Layer             | File                                         | Content                                                                                                                                                                                                                                                                                                 |
| ----------------- | -------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Core (pure)       | `src/beep_core.h` (new, header-only)         | No Arduino, no settings global: everything comes in as arguments (`now_ms`, settings snapshot, own call). Sequencer, pattern builders, Morse, alarm state, classifier, pin-level mapping.                                                                                                               |
| Glue (all boards) | `src/beep.h`, `src/beep.cpp` (new)           | Owns the one core state; reads `meshcom_settings` and `millis()`; public API `beepTick()`, `beepTone(hz, ms)`, `beepWake()`, `beepStart()`, `beepSleep()`, `beepPos()`, `beepOnText(aprsmsg, group)`, `beepAlarmClear()`, `beepAlarmTest()`; calls the board output. Stubs on boards without an output. |
| Output T114       | `src/nrf52/t114_beep.cpp/.h` (kept, slimmed) | DH1FR's `pwmOn()`/`pwmOff()` unchanged, exposed as `beepOutTone(hz)` / `beepOutOff()`. File name and header comment kept: credit to DH1FR.                                                                                                                                                              |
| Output ESP32      | `src/esp32/beep_esp32.cpp/.h` (new)          | LEDC tone on the buzzer pin, polarity, LED pin. T-Deck and T-Deck Plus: the event maps to `audio_play_file_or_cw()` instead (U5).                                                                                                                                                                       |

### 4.2 Core (`beep_core.h`)

- **Sequencer:** `BeepStep {hz, ms}`, `BeepSeq` with 128 steps, index, running flag, step start and length.
  `beepSeqTick(seq, now)` returns the output change for this pass (`hz`, 0 = silence, or "no change"); wrap-safe as
  today. A request while a single-tone sequence runs is ignored (T114 behaviour).
- **Patterns:** builders for msg, group, pos, start, wake, sleep and Morse with DH1FR's exact values (section 3.1).
  Sleep stays blocking, but the wait loop lives in the glue (`beepSleep()` ticks with `delay(5)` as today), not in the
  core.
- **Alarm:** state `{kind NONE|DM|EMC, start_ms, timeout_ms, call[10], ids[8], head}`.
  - DM cycle: Morse of the sender (builder above) then a 3000 ms silent step; EMC cycle: 3 x (3400/100, 0/100) then
    0/400. At the end of a cycle the glue rebuilds the same cycle while the alarm is active.
  - `beepAlarmTrigger(kind, call, now)`: restarts the timeout; EMC replaces DM, DM never replaces EMC (only restarts
    its timeout); a new DM sender replaces the Morse call. An alarm preempts a running single-tone sequence; single
    tones during an alarm are dropped.
  - `beepAlarmClear()` returns whether an alarm was active (used by the click). Timeout ends the alarm exactly at
    `start + timeout` (wrap-safe).
- **Classifier** `beepClassify(dest, src, own_call, group_no, emgrp, msg_id, alarm_on, &ring)` -> `MSG | GROUP | DM |
DM_ALARM | EMC_ALARM | NONE`:
  - `dest == own_call` -> `DM_ALARM` if alarm on, else `DM` (Morse once, as today).
  - `group_no > 0 && group_no == emgrp && emgrp > 0` -> `EMC_ALARM` if alarm on, else `GROUP`.
  - `group_no > 0` -> `GROUP`; else `MSG`.
  - `src == own_call` -> `NONE` (own echo). An alarm kind whose `msg_id` is in the 8-id ring -> `NONE` (K3, second
    layer behind `dmDedupCheck`; covers the DM without `{NNN` and the UDP path).
  - The caller passes `group_no` (result of `CheckGroup()`), so the core needs no `aprs_functions`.
- **Pin level:** `beepIdleLevel(active_low)` and `beepLedLevel(on, active_low)`; LED on while the current step has
  `hz > 0` (V10).

### 4.3 Trigger and click

- **Single site** (U6): `sendDisplayText()` `loop_functions.cpp:3257-3267` becomes board-neutral
  `beepOnText(aprsmsg, CheckGroup(aprsmsg.msg_destination_call));`. RF, UDP gateway (`udp_frame.cpp:534`) and
  store-node releases all reach it; RM, pong, `{MCP}/{SET}/{CET}` do not (section 3.2). No hooks in
  `lora_functions.cpp` or `udp_frame.cpp`.
- **T-Deck** (U5): `msg_focus_and_alert()` keeps wake and focus but no longer queues audio; the T-Deck output of
  `beepOnText()` queues `audio_play_file_or_cw(node_audio_msg, 12, 'r')` for every text that sounded before (DM,
  group, `*`), gated by `--mute` only (P4). Net effect: same sound, one call site.
- **Position:** `sendDisplayPosition()` calls `beepPos()` on every board (T-Deck: no sound, as today).
- **Click** (V8): `if(beepAlarmClear()) return;` as the first statement of `singleClick()`, before the debug print,
  the T5 return and the T114 display wake.
- **Tick:** `beepTick()` once per pass in `esp32loop()` and in the nRF52 loop (replaces `t114BeepTick()`).
- **Boot and sleep:** T114 boot tones as today (`nrf52_main.cpp:2664-2680`, renamed). ESP32: start tone on the first
  loop pass, wake tone when the wake cause is a button (EXT0/EXT1), sleep tone in `esp32EnterDeepSleep()`; all only
  with `--beep on` and an output configured.

### 4.4 ESP32 output (`beep_esp32.cpp`)

- Init after the settings load and pin repair: `pinMode(OUTPUT)` and the idle level written **before** anything
  else, so an active-low module stays silent at boot.
- Tone: `ledcSetup(BEEP_LEDC_CH, hz, 8)`, `ledcAttachPin(pin, ch)`, `ledcWriteTone(ch, hz)`; silence: detach and
  write the idle level. `BEEP_LEDC_CH` 4: in the 2.x core channels pair on one timer (0/1 = `SCREEN_BL`), channel 4
  has its own timer; W2 re-checks every LEDC user per board.
- LED: `digitalWrite`, active high; V3 polarity applies to the buzzer only.
- Before deep sleep: idle level held (`gpio_hold_en`) so a floating pin cannot sound an active-low module.

### 4.5 Settings

| Member (`meshcom_settings.h`) | NVS key          | Range, default   | List                                          |
| ----------------------------- | ---------------- | ---------------- | --------------------------------------------- |
| `node_beep` (exists)          | `node_beep`      | bool, off        | `SETTINGS_PERSIST_ONLY_LIST` (both platforms) |
| `node_beep_alarm`             | `node_beepalarm` | 0..1, 0          | `SETTINGS_PERSIST_ONLY_LIST`                  |
| `node_beep_time`              | `node_beeptime`  | 10..3600 s, 60   | `SETTINGS_PERSIST_ONLY_LIST`                  |
| `node_beep_emgrp`             | `node_beepemg`   | 0..99999, 0      | `SETTINGS_PERSIST_ONLY_LIST`                  |
| `node_beep_pin`               | `node_beeppin`   | 0..48, 0 = none  | `SETTINGS_PERSIST_WX` (ESP32)                 |
| `node_beep_led`               | `node_beepled`   | 0..48, 0 = none  | `SETTINGS_PERSIST_WX` (ESP32)                 |
| `node_beep_pol`               | `node_beeppol`   | 0 high, 1 low; 0 | `SETTINGS_PERSIST_WX` (ESP32)                 |

No row in `config_json.h` (P1). `[PERSIST];sound;...` read-back gets every new key.

### 4.6 Pins

- `PIN_FN_BUZZER` and `PIN_FN_BEEPLED` join `PinFunc` (short names `buz`, `bled`; Pins page labels "Buzzer",
  "Beep LED"; params `beeppin`, `beepled`). No board default; effective = stored pin if > 0. Claimed while set (P3).
  Output functions: refused on input-only pins by the existing rule.
- Load repair: both added to the table in `esp32_flash.cpp:325-331`.
- Remote management `pins` unchanged (V12).

### 4.7 Commands and web

| Command                  | Boards      | Effect                                                                                                |
| ------------------------ | ----------- | ----------------------------------------------------------------------------------------------------- |
| `--beep on/off`          | T114, ESP32 | V1; ESP32 hint when neither pin nor LED is set (V2)                                                   |
| `--beep alarm on/off`    | T114, ESP32 | V4                                                                                                    |
| `--beep time <10..3600>` | T114, ESP32 | V7                                                                                                    |
| `--beep emgrp <n>`       | T114, ESP32 | V11, warning of P7                                                                                    |
| `--beep pin <gpio\|0>`   | ESP32       | V2, through `pinCanAssign()`; refusal names the owner                                                 |
| `--beep led <gpio\|0>`   | ESP32       | V10, same check                                                                                       |
| `--beep pol high/low`    | ESP32       | V3; re-applies the idle level at once                                                                 |
| `--beep test`            | T114, ESP32 | one DM cycle with the own callsign, then one emergency cycle; local, no timeout, works with alarm off |
| `--beep clear`           | T114, ESP32 | ends a running alarm                                                                                  |
| `--beeptest <Hz> [ms]`   | T114, ESP32 | unchanged range                                                                                       |

- On the T114 `pin/led/pol` answer "not on this board"; on the T-Deck the whole family answers per P4; on other
  nRF52 boards the rung stays absent (as today).
- `--info`: one `...BEEP` line on T114 and ESP32 (on/off, alarm, time, emgrp; ESP32 also pin, led, pol). Console
  prefix `[BEEP]`.
- Web setup (ESP32 except T-Deck): rows for on/off, alarm, time, emgrp, pin, LED, polarity, each mapped to the console
  command (precedent `windpin`); Pins page shows the two new functions.
- BLE: `BEEP` stays T114-only in SN1 (P6); no new BLE keys.

### 4.8 Out of scope

RAK4631, T-Echo and other nRF52 boards; BLE registers and the ESP32 `BEEP` key (BLE-SN-01); remote management
`pins`; settings backup export; quiet hours; a MeshCom emergency message type; using the board LED as the beep LED
(it is a claimed pin).

## 5. Waves

File ownership is exclusive per wave. One `pio` process at a time (`piolock.sh`). An advisor review gates every
wave commit.

### W0 - preconditions

- Decisions are complete (section 2); nothing to confirm.
- WXPAGE-01 is done first (shared test release).
- Optional, operator only: contact DH1FR about the split before the upstream PR.

### W1 - core, pin functions, settings (two writers in parallel)

| Owner | Files                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                           |
| ----- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| W1-A  | `src/beep_core.h` (new), `test/test_beep_core/` (new), `platformio.ini` (new env `native_beep_core` only), `test/golden/native/variant-ini-effective.json` (regenerated)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                        |
| W1-B  | `src/pin_policy.h`, `src/pin_board.cpp`, `src/pin_board.h`, `src/pin_assign_json.h`, `src/meshcom_settings.h`, `src/settings_schema.h`, `src/esp32/esp32_flash.cpp` (pin repair table), `src/command_functions.cpp` (`[PERSIST]` read-back only), `test/golden/persist_readback_lint.py` (aliases, if needed), `src/web_functions/web_functions.cpp` (Pins JSON only), `src/web_functions/web/mc.js` (Pins labels), `src/web_functions/web_assets.h` (regenerated), `tools/webgui_pins_test.js`, `test/test_pin_policy/`, `test/test_pin_status/`, `test/test_wx_pins/`, `test/test_settings_members/`, `test/test_esp32_settings_nvs/`, `test/test_nrf52_settings_paths/`, `test/test_command_setters/` (only if a settings expectation fails) |

- W1-A tests, written first and red before `beep_core.h` exists:
  - T114 equivalence: every pattern builder produces exactly the step lists of today's `t114_beep.cpp` (section
    3.1), Morse of `DK5EN-14` equals the hand-derived list, SSID left out, unknown characters skipped, 128-step cap.
  - Sequencer: tick timing, ignore-while-running, wrap of `millis()`.
  - Classifier: DM to own call (alarm on/off), other DM not; same msg-id twice alarms once; emergency group with
    alarm on/off, other groups single tone, emgrp 0 = off; own echo `NONE`.
  - Alarm: DM and EMC cycle step lists, repeat, timeout ends exactly at the limit, clear ends at once and reports it,
    new trigger restarts the timeout, EMC over DM, DM does not replace EMC, single tone dropped during an alarm.
  - Pin levels: polarity and idle level; LED follows `hz > 0`.
- W1-B: two output pin functions with load repair and refusal (board pins, other functions, input-only, `--gpio`),
  claimed while set; Pins JSON and labels (regenerate `web_assets.h`); six new settings rows (section 4.5) with
  `[PERSIST]` read-back; nRF52 keyed store round-trips the three common rows; remote management `pins` reply
  unchanged. Run `test/golden/settings_schema_lint.py` and report the new UNCLASSIFIED rows.
- Gate: both native envs touched, `node tools/webgui_pins_test.js`, `python3 tools/gen_web_assets.py --check`,
  `python3 test/golden/persist_readback_lint.py`, `tools/regression.sh --changed`.

### W2 - glue, outputs, trigger, commands, web (two writers in parallel, after W1 is committed)

| Owner | Files                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                               |
| ----- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| W2-A  | `src/beep.h`, `src/beep.cpp` (new), `src/nrf52/t114_beep.cpp`, `src/nrf52/t114_beep.h`, `src/esp32/beep_esp32.cpp`, `src/esp32/beep_esp32.h` (new), `src/loop_functions.cpp` (trigger, position tone, include), `src/t-deck/lv_obj_functions.cpp` (audio out of `msg_focus_and_alert()`), `src/onebutton_functions.cpp` (click), `src/nrf52/nrf52_main.cpp`, `src/nrf52/nrf52_sleep.cpp` (renames), `src/esp32/esp32_main.cpp` (tick, init, boot and wake tone), `src/esp32/esp32_sleep.cpp` (sleep tone, pin hold), `test/test_beep_core/` (source-pin cases only) |
| W2-B  | `src/command_functions.cpp` (`--beep` family, help, `--info`, `--beeptest` on ESP32), `src/web_functions/web_setup.cpp` (setup rows), `src/web_functions/web_functions.cpp` (setup page elements), `src/web_functions/Web-API_documentation.txt`, `test/test_web_diff/golden/` (new cases), `test/test_command_toggles/`, `test/test_command_setters/` (only if an expectation fails)                                                                                                                                                                               |

- Interface W2-A to W2-B: only `src/beep.h` (W2-A writes it first; the brief carries the stub with `beepTone()`,
  `beepAlarmClear()`, `beepAlarmTest()`, `beepOutputApply()` for a changed pin or polarity) and the W1 settings.
- W2-A source-pin tests (red before, green after): the trigger in `sendDisplayText()` sits after the pong/`{MCP}`/
  `{SET}`/`{CET}` returns and outside any board guard; `msg_focus_and_alert()` no longer calls
  `audio_play_file_or_cw()`; `beepAlarmClear()` is the first statement of `singleClick()`; no `t114Beep*` symbol
  left outside `t114_beep.*`.
- Gate: `pio run` for `vision-master-e290`, `heltec_wifi_lora_32_V3`, `ttgo_tbeam`, `t-deck`, `heltec_t114`,
  `wiscore_rak4631` (compile only), RAM/flash against the previous commit (T114: measured +1.4 kB flash, +304 B RAM in A3a for alarm, classifier and test pattern; accepted),
  `tools/regression.sh --changed`.

### W3 - docs and full gate (orchestrator)

- `python3 tools/suite_map.py --write`, `docs/test-suite-map.md`, `docs/gpio-pin-map.md` (two new functions), command
  reference, BACKLOG row `NOTIFY-01`, RESUME, campaign doc, this plan's status.
- Full host gate `tools/regression.sh --stage 1,2`; `/fable-review` of the W1+W2 diff: T114 behaviour unchanged, no
  alarm on ACK/pong/RM/own echo/retry, click consumption and no T114 display wake, T-Deck sound once per text, pin
  refusal, idle level at boot.

### W4 - bench (our hardware)

- Load `/bench`, run `tools/bench/identity_guard.py`, TX power at most 2 dBm, test traffic only to group 9999 or as
  a DM to an own node. Never broadcast.
- **Heltec V3** with an LED or buzzer on a free pin (2, 4, 5, 6): `--beep on`, `--beep pin <p>` or `--beep led <p>`.
  - Alarm off: DM from another own node -> Morse once; group 9999 text -> group tone.
  - `--beep alarm on`: DM -> repeating Morse, click clears; second DM -> timeout ends it (`--beep time 10`); the
    same DM retried by the sender -> no new alarm.
  - `--beep emgrp 9999`, text to group 9999 -> emergency pattern; a DM during it keeps the emergency pattern.
  - `--beep test`, `--beep clear`, `--beeptest 3400 200`; with a buzzer module both polarities.
- **T-Deck DK5EN-14** (trigger move): DM and group 9999 text play the sound file once (not twice); `--mute on`
  silences; own sent message silent; `--beep` answers per P4.
- **No T114 on the bench:** its unchanged behaviour rests on the W1 equivalence tests, the W2 build and the W3
  review; the field test falls to T114 users (DH1FR) after the release.

### W5 - SP2ONG's E290 (with WXPAGE-01)

- One fork test release by the `/release-firmware` recipe, together with WXPAGE-01; post in #1253 and #1254.
- His setup: `--beep pin <his pin>`, `--beep pol low`, `--beep on`, `--beep alarm on`, optional `--beep emgrp <n>`
  and `--beep led <pin>`.
- Ask for: a serial log of one DM alarm cleared by click and one ended by timeout, and whether the tone is loud enough.

### W6 - upstream

- One commit of the BULK-PR-01 PR (decision 15). The German PR body credits DH1FR's module and states that T114
  behaviour is unchanged.

## 6. Acceptance

- Native suites and the full host gate green; E290, V3, T-Beam, T-Deck, T114 and RAK4631 build; advisor without a
  blocking issue.
- With the defaults (`--beep off`, alarm off) no behaviour change on any board; T114 with `--beep on` sounds exactly
  as before (equivalence tests); T-Deck sounds as before.
- Bench W4 passes all cases; SP2ONG confirms tone, click and timeout on the E290.

## 7. Risks

| Risk                                                                                       | Handling                                                                                                           |
| ------------------------------------------------------------------------------------------ | ------------------------------------------------------------------------------------------------------------------ |
| The split changes T114 timing or pitch                                                     | Step-list equivalence tests in W1-A; DH1FR's PWM code moved, not rewritten; advisor in W3                          |
| No T114 on the bench                                                                       | Build and host tests only; release note asks T114 users to report                                                  |
| Active-low module sounds at idle, at boot or in deep sleep                                 | Idle level written before the pin becomes an output; `gpio_hold_en` before deep sleep; `--info` shows the polarity |
| T-Deck plays twice or not at all after the trigger move                                    | Source-pin test (audio only at the trigger); bench on DK5EN-14                                                     |
| Alarm on things that are not new DMs (ACK, pong, RM, retry, own echo)                      | Single trigger after the early returns; `dmDedupCheck` plus the core's msg-id ring; tests in W1-A and W2-A         |
| Emergency group filtered out by `--setgrp`                                                 | Warning in `--beep emgrp` (P7)                                                                                     |
| Two texts in one loop pass: only the last is displayed, so an emergency text can be masked | Existing single-slot behaviour (section 3.2); noted, not changed here                                              |
| Click loses its normal function during an alarm                                            | Intended (V8); only while an alarm is active                                                                       |
| No button (`--button` off): the click cannot clear                                         | Timeout (V7) and `--beep clear` end it                                                                             |
| LEDC channel or timer collision with a PWM backlight                                       | Channel 4 on its own timer; checked per board in the W2 build                                                      |
| `PinFunc` growth breaks the Pins page or its tests                                         | W1-B owns all `PIN_FN_COUNT` users and the JS test                                                                 |
| nRF52 keyed settings file grows                                                            | Three small int rows; `test_nrf52_settings_paths` in W1-B                                                          |
