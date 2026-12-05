# BULK-PR-01 phase A review: Fable verdict

Scope: `9e60071f..53e4e853` on `fork-dev` (waves A1-A3b, N1-N7). Eight finders (correctness N1/N2, TX path N3/N5,
beeper/E290 N6/N7, wire format, test-suite audit, security, platform R1-R3, DRY/altitude), five Opus verifiers. Full
host gate on the reviewed tree: PASS (156 envs, 4790 Unity cases; `tools/bench/runs/harness/gate-phaseA-full-20261205.log`).
Wire format: no defect (SN2 worst case 124/244 bytes, APRS bytes unchanged with the INA226 switch on, EXTUDP msgid
81/120, ack 95/160).

Fix wave: A3c (campaign doc). IDs below are the A3c item IDs.

## Firmware findings

| ID  | Severity | File                                                | Finding and failure                                                                                                                                      | Fix                                                                                   |
| --- | -------- | --------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------- |
| F1  | medium   | `src/kiss_functions.cpp:377,410`                    | Retry-cap key hashes the text after `aprsExtractMsgNo()` cut `{nn`; plan P5 says key includes `{nn`. 5th new "73" to one station within 600 s gets 0x08. | Pure key function in `kiss_rate.h` folding in `clientNn`; host test; drop inline FNV. |
| F2  | low      | `src/txring_functions.cpp:517`                      | `txRingUserWaiting()` prio-1 branch accepts READY only; own one-shot DMs (prio 1 DONE) do not pause KISS. Plan P6 (a): READY or DONE.                    | Accept DONE for prio 1.                                                               |
| F3  | low      | `src/extudp_functions.cpp:512-525`                  | On boards without a socket (T114, T-Echo) a stale stored EXTUDP bit fills the ack rings; then every status prints "ring full".                           | Early return under the no-socket guard.                                               |
| F4  | low      | `src/web_functions/web_setup.cpp:293-294`           | `beepOutputApply()` runs after a refused web pin setter and ends a running alarm.                                                                        | Delete; fix `Web-API_documentation.txt:134`.                                          |
| F5  | low-med  | `src/command_functions.cpp:2190-2197`               | WP_DISP deep-sleep branch skips `beepSleep()`; active-low module can sound during sleep (plan 4.3/4.4).                                                  | `beepSleep();` first in that branch.                                                  |
| F6  | low      | `src/wx_btn_page.h`, `sendDisplayText()`            | A text drawn while the E290 weather page is up leaves page state set: next BOOT only closes, 30 s timeout redraws the status page over the new message.  | Foreign-draw event in the page state machine, hook in `sendDisplayText()`.            |
| F7  | med-low  | `src/pin_board.cpp:707-712`                         | `pinAssignAvail()` offers BUZZER/BEEPLED on T-Deck/T-Deck Plus, where every write fails.                                                                 | Same T-Deck exclusion as `web_setup.cpp:217`.                                         |
| F8  | low      | `src/command_functions.cpp` `--beep pin/led`        | Setters skip `gpioFnWins()`: a stale `--gpio` held bit lets `--gpio <p> release` / `--gpioctl off` switch the live beeper pin to input.                  | Call `gpioFnWins()` like the other pin setters.                                       |
| F9  | low      | `src/esp32/esp32_main.cpp:3728`                     | T-Deck Pro has no `btn.tick()`: alarm cannot be clicked off (plan V8); ends by timeout or `--beep clear`.                                                | Document the exception in the `--beep` help line.                                     |
| F10 | low      | `src/esp32/beep_esp32.cpp:116-124`, `pin_board.cpp` | Non-RTC pads get no deep-sleep hold (plausible).                                                                                                         | `pinBoardLoadedUsable()` refuses strapping pins for BUZZER/BEEPLED.                   |
| F11 | low      | `src/lora_functions.cpp:889-902, 4174-4178`         | Dead `s_relayNoiseInited` lazy init inside the RAK critical section; `INSTR_RELAYNOISE` wrapped in a redundant `#if` and a redundant on-check.           | Remove; one-line hook.                                                                |

## Test findings

| ID  | Risk   | Test                                              | Hole                                                                                                                                               | Fix                                                                                             |
| --- | ------ | ------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------- |
| T3  | high   | `test_command_setters` A3b slices                 | Fixed 400/1600-char windows overrun into the next rung: dropping `save_settings()` or `beepOutputApply()` passes.                                  | Slice to the next `commandCheck(`, strip comments, assert order refuse < assign < save < apply. |
| T5  | high   | none                                              | `src/beep.cpp` compiled by no test: `beepOnText` kind mapping, emgrp, 3600 bound unpinned.                                                         | Native env with stubbed outputs, table of message cases.                                        |
| T7  | medium | `test_web_beep_word_params_refuse_unknown_values` | Deleting the refusal `return;` passes; `"low"                                                                                                      |                                                                                                 | "on"` active-low mapping unpinned. | Assert `return;` between FAIL and `commandAction(`, the literal. |
| T1  | medium | `test_extudp_ack_mirror` web rows                 | Rows pinned by name: wrong field, row type, widened guard pass.                                                                                    | Assert exact row text inside the board guard.                                                   |
| S1  | medium | `test/golden/settings_schema_lint.py`             | Loader reads only `SETTINGS_PERSIST_ONLY_LIST*` bodies, not the nested `SETTINGS_PERSIST_WX` rows (beeper pins, weather); unclassified only warns. | Expand the nested macro, classify the 3 beeper fields, assert WX rows parsed.                   |
| T8  | medium | `test_kiss_ax25`, `test_csma_timing`              | `kissRateCharge(` searched file-wide; CSMA pin matches commented code.                                                                             | Anchor each search after its send call; strip comments.                                         |
| T6  | medium | `test_pin_status`                                 | `case PIN_FN_BUZZER:` first matches `pinBoardEffective`.                                                                                           | Slice the `pinAssignAvail` body.                                                                |
| T4  | low    | `test_command_setters`                            | Pin-policy order and emgrp range unpinned.                                                                                                         | Covered by the T3 slicing.                                                                      |
| T2  | low    | `test_esp32_settings_nvs`                         | Old-store precondition vacuous.                                                                                                                    | Assert each key exists before the erase.                                                        |
| T9  | low    | `test_wx_btn_page`                                | Gate texts and precedence untested.                                                                                                                | Exact text and precedence cases.                                                                |
| T10 | low    | `test_extudp_ack_mirror`                          | Stale header comment; `posTagSet` arg swap passes (first match is a comment).                                                                      | Strip comments, fix header.                                                                     |

## A3c advisor round 1 (REWORK, fixed by the orchestrator)

- F5 moved: `beepSleep()` first in the first `WP_DISP` block, before `Platform::loraToSleep()` / `prepareToSleep()`
  (VEXT still on); pinned in `test_command_toggles`.
- F6: both `wxBtnForeignDraw()` hooks pinned (pong and text, each in its E290 guard, text hook after `bSetDisplay=true`).
- F9, F11: own source pins in `test_command_toggles`. S1: `exit_code()` in the lint, self-test case for unclassified.
- F10: reason corrected (loader matches the setter; a strap pin can change the boot mode). A refused stored pin now
  prints `[BEEP] stored gpio ... not usable` in `beepOutInit()`. **Accepted gap (operator call):** non-RTC pads (ESP32
  16-23, S3 22 and up) get no deep-sleep hold; an active-low module there may click during sleep.

## Deferred to the port (phase B)

- `BEEP_DISPATCH_HOST` seam in `src/beep.cpp` (test-only include switch): drop it on the PR branch.

- `externAckDrops()`/`externAckDropsRing()`: only tests call them; keep on `fork-dev`, leave out of the PR.
- `web_assets.h`: regenerate on the PR branch, never cherry-pick the blob (port map already says so).

## Refuted or declined (do not re-investigate)

- Silent ack/msgid drop without IP or in AP mode: guards unchanged from base; D7 covers ring overflow, which is counted.
- A9 gate broader than D6: every `sendMessage` caller tags an origin except KISS (excluded) and RM (DM only, `!bDM`).
- `--beep alarm onfoo` accepted: `command_match.h:88-91` requires a word end; `test_command_match` covers it.
- emgrp alarm DoS: decision 21, opt-in, per-msg-id dedup, `--beep clear`.
- Weak frames steer the noise median: samples are RSSI minus SNR (noise floor), capped 4.5 s, opt-in.
- KISS position drop reported OK: unchanged line; pool depth gate (>= 5) blocks first on every board.
- Relay noise penalty lost behind a non-relay head: `OnRxDone` always recomputes the wait with the penalty; residual edge
  (head leaves unsent) not reproduced.
- Stats guards skip prio 6: intended (plan N3 lines 80-81, KISS has own counters).
- "no sensor" on every board: intended (D1, plan lines 70, 103-104, 127); rotation skips the page without a sensor.
- GPIO12 strap at wake: strap latched at power-on only (not datasheet-checked; F10 covers the hold gap).
- DRY declined: one macro for the 11 web guards (brings back the include-order trap), beepalarm/beeppol helper (types
  differ), ack ring struct (follows `ext_queue_core.h` signature), named 0x00-0x02 status codes (upstream style),
  E290 glue block (pure logic already in `wx_btn_page.h`). The other seven inline FNV copies stay.
- T12 config export canonicalisation copy: import checks CRC; T11 buz/bled pins rows: generic path covered.
