# Campaign POWER-SAVE-01: independent power switches

Goal (operator, 2026-12-24): solar nodes save power with switches that work on their own. `--lowpower` only caps the CPU
frequency and allows light sleep. WiFi, Bluetooth and GPS are switched separately. A display that is off sleeps, on every
board. State: facts collected by reading the code, plan waits for the operator's decisions. Nothing is measured yet.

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

| Wave | Content                                                                                                                                                           | Boards on the bench                     |
| ---- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------- | --------------------------------------- |
| 1    | Display sleeps when off, wakes for message, button and command; defects 1-9                                                                                       | Heltec V3, RAK4631, T-Beam, T-Deck Plus |
| 2    | `--lowpower` untied: CPU cap and light sleep only; WiFi, display and GPS lines removed; blockers for GPS, wind and soft serial; RAK sensor rail gets its own rule | Heltec V3, RAK4631                      |
| 3    | `--ble on/off` on all boards, stored, with a web switch; guard against locking oneself out                                                                        | all                                     |
| 4    | `--gps off` really switches off: pins on T-Deck Pro, sleep command to the module where the supply is shared                                                       | T-Beam, T-Deck Plus                     |
| 5    | CPU cap on all ESP32 boards, light sleep on more boards one by one                                                                                                | T-Beam, T-LoRa V2.1                     |

## Decisions for the operator

1. What may happen when WiFi and Bluetooth would both be off.
2. Nodes that run `--lowpower on` today: keep WiFi, display and GPS off after the update, or not.
3. The hourly position in `--lowpower`: remove or keep.
