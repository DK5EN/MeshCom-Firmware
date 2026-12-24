# Campaign DRY-TWINS-01: one implementation instead of parallel copies

Goal: a fix is made once. Operator go: 2026-12-24, in the order below. Battery measurement is not part of it.
After a compaction re-read `~/.claude/skills/orchestrate-waves/SKILL.md` before the next dispatch or gate.

| Wave | Content                                                                                              | State |
| ---- | ---------------------------------------------------------------------------------------------------- | ----- |
| 0    | T-Decks: setup fields, switches, sending (`src/ui_common/ui_form`), `8d6d9a6fc`                      | done  |
| 1    | ESP32 and nRF52: serial commands, periodic sensor tasks, sending to the server; check for new copies | done  |
| 1b   | ESP32 and nRF52 main loops: position beacon, neighbour beacon, ping, switches loaded at boot         | done  |
| 2    | T-Deck Pro and T5: GPS driver, hardware access behind the display                                    | done  |
| 3    | T-Decks: showing the settings, received texts, MHeard list, sky view                                 | done  |

Rules: behaviour stays the same on each platform unless a difference is a bug; such a difference is named here first.

## Wave 1 (done)

`src/serial_command.cpp`, `src/loop_actions_common.cpp`, `src/udp_drain.cpp` replace the copies; `tools/dup_check.py` runs in
the golden selftest. Full gate green, 7 board images built, serial input and server traffic checked on RAK4631 and Heltec
V3 (2026-12-24). The 600 byte line buffer stays different per platform on purpose (DR-10).

## Wave 1b plan (after the plan critic, 2026-12-24)

One writer, two briefs in sequence, because both main files are shared.

1. New `src/loop_beacons.cpp/.h`:
   - `loopPositionBeacon()`, `loopHeyBeacon(bool firstAllowed)` with neighbour report, gateway announce, snapshot and
     sweep, `loopPingTick()`.
   - ESP32 passes `bAllStarted` as `firstAllowed`, nRF52 `true` (test_drift_dr16_gates forbids the flag on nRF52).
     The `ENABLE_SOFTSER` extra time stays as `#if` in the shared code. `INSTR_SECTION` stays, for both.
   - Log lines: the ESP32 form for both. nRF52 changes: HEY lines come with `bLORADEBUG`; a ping is logged after the send
     with its result (before, a refused ping logged "send" and then a failure).
   - The nRF52 ping call stays inside the branch that is skipped in deep sleep. No new buffers (T114, T-Echo: 4 KB stack).
2. `settingsToFlags()` with the bits both platforms load the same way.
   - Runs before the ESP32 board LED setup (it needs the OneWire flag).
   - After it: display off reset (Wireless Paper, E213), AppLink against EXTUDP, `lowpowerLatch()`.
   - Bits of one platform only stay in the platform file.

Suites that pin moved text: test_drift_dr16_gates, test_posinfo_timer, test_lowpower_relay, test_ping_budget,
test_command_setters, test_command_toggles (line 562 is an absence check: scan the new file too), test_sset3_restore,
tools/tests/test_nrf52_gps_probe.py. Not in this wave: clock sources, radio wait, sensor start, telemetry block (fast
start 20 s against 15 s).

Acceptance: RAK4631 and Heltec V3: settings survive a restart, first position and HEY, ping answered, unanswered, refused.

## Wave 2 plan (no hardware: host tests and builds only)

- `src/ui_common/peri_gps.cpp/.h`: one GPS driver. UART and pins are parameters: a shared file must not include
  `utilities.h` or `peripheral.h`, the T5 build would silently take the T-Deck Pro headers.
- Stay per board: L76K setup (T5); satellite message, sky lock and feed (Pro).
- Fixed on the way: the T5 GPS task takes characters from the serial console; after a failed GPS start leaving the GPS page
  suspends the main loop (both boards).
- BQ27220 battery functions and GPS pass-through functions of the two port files move to `src/ui_common/`.
- The menu screens of `ui_deckpro.cpp` and `ui.cpp` stay separate; correct the reason in `tools/dup_allow.tsv`.
- Own native test, with the failed start.

## Wave 3 plan

- `src/ui_common/ui_view.cpp/.h`: `uiTimeOrAge()`, one MHeard row, the GPS and TRACK text (about 80 nearly equal lines).
- `ui_form`: field rules (length, allowed characters) for both, `uiSwitchState()` next to `uiFormSwitch()`.
- `src/ui_common/ui_sky.cpp/.h`: rings, letters, projection loop; dot style per board.
- The message header stays per device (tabs on the T-Deck, one text on the Pro).

Bugs to fix here:

- T-Deck altitude: digits only, so "not set" shows as 1 and Save stores 1 m; -5 becomes 5. Allow "-", five characters,
  unset is empty, empty keeps the value.
- T-Deck Pro shows the `{NNN` acknowledge marker, received and sent; OLED, TFT and T5 as well: `msg_body_visible_len()`.
- T-Deck Pro shows web server and access point as on while WiFi is off.
- Found in the review: Save without touching a field changed the setting. A UTC offset of 5.75 was stored as 5.8, a
  position with more than four decimals was rounded and its filter restarted.
- The Heltec T114 message list showed the acknowledge marker as well.

Side effect, accepted: a text that ends in "{" and one to five digits ("{2026") loses that part on every display, as on
the T-Deck and in the web interface before. The transmitted text is unchanged.

## Slicing of waves 2 and 3 (run together)

| Writer | Files                                                                                                                 |
| ------ | --------------------------------------------------------------------------------------------------------------------- |
| A      | wave 2: new GPS and battery files, both `peri_gps.cpp`, both port files, both `peripheral.h`, test_live_fu, new suite |
| B      | `ui_view.*`, `ui_form.*`, `ui_deckpro.cpp`, `lv_obj_functions.cpp`, `event_functions.cpp`, `test/deckpro_ui`          |
| C      | `ui_sky.*`, both `*_gps_sky.cpp`, `loop_functions.cpp` (marker)                                                       |

Orchestrator: `variants/t_deck*/platformio.ini`, native envs, goldens. The full gate links no T-Deck, Pro or T5 image:
build t_deck, t_deck_plus, t_deck_pro and t5_epaper in both waves. Acceptance on the T-Deck Plus: MHeard, GPS text, sky,
Save with altitude unset and with -5.

## Result of waves 1b, 2 and 3 (2026-12-24)

Equal lines of the two main programs: 199 before, 103 now. GPS driver, hardware access, sky view and the shared T-Deck
texts: no copies left. Full gate green (6,276 cases), seven board images built, three independent reviews without a
blocking finding.

- RAK4631 and Heltec V3: three changed switches survive a restart, first beacons sent after the start. RAK4631: ping
  answered and unanswered. A refused ping is covered by host tests only.
- T-Deck Plus: all screens looked at (screenshots), altitude -5 saved, an empty altitude field keeps the value.
- T-Deck, T-Deck Pro, T5, T114: built, no device test.

## Follow-ups

- `--wx` after an MCU-811 reading is run with "from phone" on nRF52 and without on ESP32; decide which is right.
- Accepted copies with their reason: `tools/dup_allow.tsv`.
- `--ina226 off` is lost at a restart on both platforms: `setupINA226()` overwrites the stored switch.
- `gps_fix` stays 1 after the signal is lost (T-Deck Pro and T5): TinyGPS++ never clears its valid flag.
- Telemetry block of the main loops: fast start 20 s (ESP32 with SOFTSER) against 15 s; merge after a decision.
