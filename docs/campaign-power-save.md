# Campaign POWER-SAVE-01: independent power switches

Goal (operator, 2026-12-24): solar nodes save power with switches that work on their own. `--lowpower` only caps the CPU
frequency and allows light sleep. WiFi, Bluetooth and GPS are switched separately. A display that is off sleeps, on every
board. State: waves 1 and 2, the nRF52 voltage converter and the V4.3 path pin are done and tested on devices (see
"Device results"); waves 3 and 4 with `--rxamp` are next, briefs written. After a compaction re-read
`~/.claude/skills/orchestrate-waves/SKILL.md` before the next dispatch or gate. Facts collected by reading the code. Nothing is measured yet.

## Facts

**Display off**

| Boards                                         | Today                                                                                                              |
| ---------------------------------------------- | ------------------------------------------------------------------------------------------------------------------ |
| OLED (about 20 envs, also T-Beam, Heltec, RAK) | Black frame, controller runs on. The sleep command comes only in deep sleep and in the Heltec V3 low-power profile |
| T114, Wireless Tracker, T-Connect Pro          | Controller sleeps, backlight off                                                                                   |
| T-Deck, T-Deck Plus                            | Controller sleeps, backlight off; touch runs on                                                                    |
| T-Deck Pro                                     | Panel hibernates after each refresh; `--display off` has no effect                                                 |
| E290, E213, Wireless Paper, T-Echo             | Booster off after a refresh, no deep sleep command                                                                 |
| T5 e-paper                                     | Panel supply off after a refresh, front light keeps its level                                                      |

**Switches**

| Switch       | Today                                                                                                                      |
| ------------ | -------------------------------------------------------------------------------------------------------------------------- |
| `--lowpower` | Heltec V3 and RAK4631 only, needs a restart. Also turns off WiFi or Ethernet, display and GPS, position hourly             |
| `--wifi`     | All ESP32 boards, stored, radio really off. Safeboot ignores it during an update. Device checks A1-A11 are open            |
| `--ble`      | T-Deck, T-Deck Plus, T-Deck Pro only                                                                                       |
| `--gps`      | Cuts the supply on T-Beam, Heltec V4, T-Beam 1W, FakeTec, E213 and E290, standby on T114. On all others the module runs on |

**Limits**

- The ESP32 cannot light sleep while WiFi is on. With WiFi on, `--lowpower` is only the CPU cap.
- Boards whose console is the USB port of the chip lose the console in light sleep. Boards with the radio interrupt on a pin
  of 32 or higher (T-Deck, T3-S3) need other wake code.
- GPS characters, wind pulses and soft serial data are lost while the chip sleeps: these must block light sleep.
- nRF52 already sleeps between tasks in every mode and has no CPU frequency switch.

## Defects found

1. OLED never sleeps when off (`display_sleep.cpp`).
2. Heltec V3 with `--lowpower`: nothing wakes the OLED until the next restart.
3. A button press leaves a display that is stored as off switched on, except on the T114.
4. "TRACK POSITION SENT" is drawn while the display is off.
5. Wireless Tracker: a message lights the backlight but the text is missing.
6. T-Connect Pro: deep sleep leaves the panel running.
7. E290, E213, Wireless Paper: the panel is reset and configured again while off.
8. T5: `--display off` and deep sleep leave the front light on.
9. T-Deck with backlight lock: writes the key light over I2C on every loop pass.

## Plan

| Wave | Content                                                                                                                                                                                                      | Boards on the bench                     |
| ---- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ | --------------------------------------- |
| 1    | Display sleeps when off, wakes for message, button and command; defects 1-9                                                                                                                                  | Heltec V3, RAK4631, T-Beam, T-Deck Plus |
| 2    | `--lowpower` untied: CPU cap on every ESP32 and light sleep on the Heltec V3 only; WiFi, display, GPS and hourly position removed; blockers for GPS, wind and soft serial; RAK sensor rail gets its own rule | Heltec V3, RAK4631                      |
| 3    | `--ble on/off` on all boards, stored, with a web switch; guard against locking oneself out                                                                                                                   | all                                     |
| 4    | `--gps off` really switches off: pins on T-Deck Pro, sleep command to the module where the supply is shared                                                                                                  | T-Beam, T-Deck Plus                     |
| 5    | Light sleep on more boards one by one: Stick V3, Wireless Paper, E22 S3, T-LoRa V2.1, T-Beam; then boards with a USB console                                                                                 | T-Beam, T-LoRa V2.1                     |

## Slicing (after the plan critic, 2026-12-24)

Waves 1 and 2 run together, then waves 3 and 4 together, then wave 5 board by board. Base: `36f812e98` plus the shared
`displayOffTick()`. One writer per file per wave; the orchestrator records the command goldens, dup, words and suite lists.

| Writer | Wave | Work                                               | Files                                                                                                                                                                                                                                                         |
| ------ | ---- | -------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| A      | 1    | Defects 1, 3, 4, 5, 6, 7                           | `display_sleep.*`, `loop_functions.cpp`, `onebutton_functions.cpp`, `tft_display_functions.*`, `esp32_sleep.cpp`, `cmd_display.cpp`, `fw_update.h` (sprite rule)                                                                                              |
| B      | 1    | Defects 8, 9, `--display off` on T-Deck Pro and T5 | `src/t5-epaper/**`, `src/t-deck-pro/**`, `src/t-deck/lv_obj_functions.cpp`, `src/t-deck/tdeck_helpers.cpp`                                                                                                                                                    |
| C      | 2    | `--lowpower` = CPU cap and light sleep             | `lowpower_*`, `esp32_main.cpp`, `nrf52_main.cpp`, `loop_beacons.cpp`, `cmd_system.cpp`, `cmd_replies.cpp`, `cmd_help.cpp`, `web_page_setup.cpp`, `web_page_info.cpp`, `web_setup.cpp`, `web/mc.js`                                                            |
| D      | 3    | `--ble` everywhere, lock-out warning               | `esp32_main.*`, `nrf52_ble.cpp`, `cmd_services.cpp`, `cmd_network.cpp`, `cmd_help.cpp`, `meshcom_settings.h`, `settings_schema.h`, T-Deck Bluetooth switches, web rows for Bluetooth and WiFi                                                                 |
| E      | 4    | `--gps off` really off                             | `gps_functions.cpp`, `cmd_position.cpp`, `cmd_toggles.cpp`, `esp32_pmu.cpp`, `ui_common/peri_gps.*`, `ui_common/gps_protocol.*`, `nrf52_main.cpp`, `configuration.h` of T-Deck Pro, Supreme and T-Echo; sensor rail of the RAK (moved here from `--lowpower`) |

## Rules for wave 1

1. `displaySleep()` and `displayWake()` are the only code that switches a controller. No effect when the state is unchanged,
   no I2C without a display object, loop task only.
2. Off: set `bDisplayIsOff`, send the black frame, then sleep. On: clear the flag, wake, draw.
3. One helper `displayWakeFor(ms)`: clears the flag, arms `DisplayOffWait`, wakes. Message, ping, pong, failed pong,
   `--oledtext` and the button use it before they draw.
4. A stored "off" and a button press: the first click only wakes and redraws, every click restarts 30 s, then off again (the
   T114 rule for all boards). A long press still changes the stored setting.
5. `--display on` wakes even when a page is held.
6. Wireless Tracker: the drawing buffer is allocated for the wake and released on sleep. This replaces the rule of
   2026-10-24 (stored setting decides). Without memory draw nothing, but leave the backlight off.
7. E-paper: after the one clear at the switch to off no reset, clear or refresh. No deep sleep command without full setup.

## Rules for wave 2

1. `lowpowerActive()` = stored and supported, no restart needed. Two abilities per board: CPU cap (every ESP32) and light
   sleep (Heltec V3 now, more in wave 5). `--lowpower off` restores the clock saved at boot.
2. Cap: 80 MHz, the lowest clock that runs WiFi and Bluetooth. Lifted while an update runs. T-Deck and T-Deck Plus stay at
   160 MHz until scrolling and sound are checked at 80.
   Classic ESP32 (T-Beam, T-LoRa V2.1 and others): 240 MHz and 80/160 MHz use different PLLs, and a change stops the clock of
   WiFi and Bluetooth. The cap is set at boot before the radios start; later changes stay between 80 and 160 MHz.
3. nRF52: it sleeps between tasks in every mode and has no clock switch. The command answers that; no web switch there.
4. Light sleep is blocked by: WiFi, connected phone, pending send, serial input as before, and new: GPS on, wind sensor, soft
   serial, sounding beeper, Ethernet, button held.
5. The button wakes from light sleep, then the node stays awake until the click is decoded.
6. The hourly position limit goes everywhere.

## Rules for waves 3 and 4

- The warning fires when no way in over the network is left and Bluetooth goes off, not only when `--wifi off` is stored. Text
  paths refuse and name the exact command (`--ble off confirm`, `--wifi off confirm`); the web page shows a dialog.
- Bluetooth runs 5 minutes after every restart and longer while a phone is connected. The stored setting never changes by it.
- GPS: pin or PMU rail where there is one; u-blox gets its sleep command where the supply is shared, after the module was
  found once at boot. Boards without either: the answer says that the module runs on.
- Flash of the RAK4631: at most 3 KB more for the whole campaign.

## Added by the operator on 2026-12-24

**Processor voltage converter (nRF52), done in code.** RAK4631, T114 and T-Echo run the processor from its DC-DC converter
(`nrf52_ble.cpp`, after `Bluefruit.begin()`). MeshCore does the same on all three. FakeTec stays on the linear regulator, its
modules differ.

**Heltec V4.3, receive amplifier bypass (writer F, with waves 3 and 4).**

- The V4.3 has another front end (KCT8103L) than the V4.2 (GC1109). It is recognised at boot: GPIO2 as input reads high on the
  V4.3, low on the V4.2. Source: MeshCore, `LoRaFEMControl.cpp`.
- V4.3 pins: GPIO7 supply, GPIO2 chip on, GPIO5 path: high while sending, low = receive with amplifier, high = receive around
  the amplifier. Our firmware never drove GPIO5 (defect 10). Fixed in code on 2026-12-24 for every V4.3 (`src/esp32/pa_control.*`, `test/test_pa_control`: red on the old code). Writer F adds only the switch.
- V4.2 keeps its pins (GPIO46 while sending) and has no bypass for receive.
- `--rxamp on|off`, stored, default on as today, takes effect at once. Other boards and the V4.2 answer n/a.
- Web setup page: switch "Receive amplifier" with the hint "Off saves about 8 mA, for solar nodes. The node then hears weak
  stations less well." Shown only when the V4.3 front end was found. The 8 mA are a figure of others, not measured by us.
- No Heltec V4 on the bench: host tests and build only.

## Acceptance

- Without a current meter no saving in mA is claimed. A dark display does not prove sleep: a diagnostic build reads the
  status byte of the OLED controller (bit 6 = off).
- Heltec V3, RAK4631, T-Beam: off sleeps; message, button and `--display on` wake it with the right content.
- `--lowpower on` leaves WiFi, display, GPS and positions alone. Heltec V3 without WiFi: slept time grows and frames are
  relayed while it sleeps. T-Beam: clock read back 80 MHz, WiFi and Bluetooth work.
- Bluetooth off: a scan finds the node 4 minutes after a restart and not after 6.

## Decisions (operator, 2026-12-24)

1. WiFi and Bluetooth both off: warn, because one can lock oneself out. The command needs a confirmation, and Bluetooth
   runs for 5 minutes after every restart.
2. No backwards compatibility. `--lowpower` means CPU throttled and light sleep on, on every platform that supports it.
   Nodes that run it today get WiFi, display and GPS back after the update: release note with the commands to set.
3. The hourly position limit is removed: on a tracker nobody would understand why no positions go out.
4. The LoRa modem stays in continuous receive. Whether the modems of the ESP32 boards can save more is researched
   separately (`docs/research/lora-modem-power.md`), no code before a decision.

## Device results (2026-12-24)

- **Heltec V3, display:** `--display off` puts the OLED controller to sleep (status bit 6 set). A direct message wakes it, 30 s
  later it sleeps again; `--display on` wakes it.
- **Heltec V3, `--lowpower on`:** clock 80 MHz at once, WiFi and GPS untouched. With WiFi and GPS off: 530 sleeps, 501 s asleep of
  900 s, 14 wakes by the radio. Five of five direct messages from the RAK4631 arrived while it slept and were acknowledged.
  Kept awake by: window after a wake 14 %, boot hold 13 %, sending 9 %, receiving 5 %.
- **`--gps off` on the Heltec V3** ends the software only (`gps.power how=none`): wave 4.
- **T-Deck Plus:** nothing is drawn while the display is off; a key and `--display on` bring back the current page.
- **RAK4631:** runs, sends and receives with the DC-DC converter, Bluetooth scan finds it; `--lowpower` answers that there is
  nothing to switch.
- **Not checked:** touch wake on the T-Deck Plus, button on a device, T-Beam (unplugged), Heltec V4, all e-paper boards, any current.

## Small open points

- E-paper: a second `--ping` while the first is pending draws no page when the panel had gone dark.
- T-Deck Pro: when ALT is the key that wakes the display, the next key types without ALT.
