# Campaign POWER-SAVE-01: independent power switches

Goal (operator, 2026-12-24): solar nodes save power with switches that work on their own. `--lowpower` only caps the CPU
frequency and allows light sleep. WiFi, Bluetooth and GPS are switched separately. A display that is off sleeps, on every
board. State 2026-12-25: built, reviewed, host-tested and, where a board is on the bench, checked on a device. Open: the
boards that are not on the bench and the current draw.

**Current draw is a field task.** It is measured by field testers, not on the bench. Without their figures no saving in mA
is claimed.

## What is built

- A display that is off sleeps and wakes for a message, a button or a command (`src/display_sleep.cpp`). A button press on
  a display stored as off wakes it for 30 s. E-paper gets no reset or refresh while off.
- `--lowpower` is stored, needs no restart and leaves WiFi, display, GPS and positions alone. CPU cap 80 MHz on every
  ESP32; T-Deck and T-Deck Plus stay at 160 MHz until scrolling and sound are checked at 80. On the classic ESP32 the cap
  is set at boot before the radios start, later changes stay between 80 and 160 MHz. nRF52 has no clock switch.
- Light sleep on the Heltec V3, Wireless Stick V3, Wireless Paper, E22 boards with S3, T-LoRa V2.1 and T-Beam (three
  versions): one path, `src/esp32/lowpower_relay.cpp`, pins in `src/esp32/lowpower_board.h`, board list in
  `src/lowpower_profile.h`. Boards with the console on the chip's own USB stay out, a light sleep drops it.
- Light sleep is blocked by WiFi, a connected phone, a pending send, serial input, GPS on, a wind sensor, soft serial, a
  sounding beeper, Ethernet or a held button. So with WiFi on, `--lowpower` is only the CPU cap.
- `--ble on|off` on all boards, stored. Bluetooth runs 5 minutes after every restart and longer while a phone is
  connected. When no way in over the network is left, switching it off needs `confirm`.
- `--gps off` really switches off where there is a supply pin or PMU rail; a u-blox gets its sleep command where the
  supply is shared, and `node_gpssleep` repeats it after a restart. Boards without either answer that the module runs on.
- nRF52: RAK4631, T114 and T-Echo run the processor from its DC-DC converter. FakeTec stays on the linear regulator.
- Heltec V4.3: the receive amplifier can be bypassed with `--rxamp on|off` (stored, default on). The figure of 8 mA saved
  is from others, not measured by us.

## Decisions (operator, 2026-12-24)

1. WiFi and Bluetooth both off: warn, because one can lock oneself out. The command needs a confirmation, and Bluetooth
   runs for 5 minutes after every restart.
2. No backwards compatibility. `--lowpower` means CPU throttled and light sleep on, on every platform that supports it.
   Nodes that run it today get WiFi, display and GPS back after the update: release note with the commands to set.
3. The hourly position limit is removed: on a tracker nobody would understand why no positions go out.
4. The LoRa modem stays in continuous receive.

## Device results (2026-12-24)

- **Heltec V3, display:** `--display off` puts the OLED controller to sleep (status bit 6 set). A direct message wakes it, 30 s
  later it sleeps again; `--display on` wakes it.
- **Heltec V3, `--lowpower on`:** clock 80 MHz at once, WiFi and GPS untouched. With WiFi and GPS off: 530 sleeps, 501 s asleep of
  900 s, 14 wakes by the radio. Five of five direct messages from the RAK4631 arrived while it slept and were acknowledged.
  Kept awake by: window after a wake 14 %, boot hold 13 %, sending 9 %, receiving 5 %.
- **`--gps off` on the Heltec V3** ends the software only (`gps.power how=none`): a module without a supply pin keeps running.
- **T-Deck Plus:** nothing is drawn while the display is off; a key and `--display on` bring back the current page.
- **RAK4631:** runs, sends and receives with the DC-DC converter, Bluetooth scan finds it; `--lowpower` answers that there is
  nothing to switch.
- **Bluetooth switch (Heltec V3, T-Beam, RAK4631):** with WiFi off the two ESP32 boards refuse `--ble off` until `confirm` is added.
  A scan finds all three nodes until 5 minutes after the restart and none of them later; `--ble on` brings them back.
- **`--gps off`:** the T-Beam cuts the supply (`gps.power how=pmu`). Heltec V3 and RAK4631 answer that the module keeps running.
  T-Deck Plus: the setting switches off and on over the web page, the sleep of the module itself was not observed.
- **Light sleep, first 15 minutes after a restart, WiFi, Bluetooth and GPS off:** Heltec V3 630 sleeps, 597 s asleep, 25 wakes by
  the radio. T-Beam v1.2 (SX1276) 562 sleeps, 530 s asleep, 32 wakes by the radio, clock 80 MHz after the restart. What kept
  them awake was mostly the boot phase and the 5-minute Bluetooth window. Five of five direct messages arrived on each board
  while it slept, no restart.
- **Light sleep over two hours (2026-12-25, WiFi, Bluetooth and GPS off):** no restart on either board. All 24 direct messages
  (12 per board, one every 10 minutes) arrived while the boards slept.

  | Board              | Asleep in 7,206 s | Per 15 minutes after the first | Sleeps | Woken by the radio |
  | ------------------ | ----------------- | ------------------------------ | ------ | ------------------ |
  | Heltec V3          | 6,098 s (85 %)    | 83 to 90 %                     | 6,370  | 96                 |
  | T-Beam v1.2 SX1276 | 6,497 s (90 %)    | 94 to 95 %                     | 6,869  | 135                |

  In the first 15 minutes the boot phase (Heltec V3) and the 5-minute Bluetooth window (T-Beam) hold the sleep off: 69 % and
  62 %. After that receiving is what keeps the Heltec V3 awake (7 to 13 %).

- **Not checked:** touch wake on the T-Deck Plus, button on a device, Heltec V4, T-Deck Pro, Wireless Stick V3, T-LoRa V2.1, the
  E22 boards with S3, the T-Beams with SX126x, Heltec V2, T-Beam 1W, the classic ESP32 boards with E22 or RA-01, all
  e-paper boards, any current.

## Open points

- E-paper: a second `--ping` while the first is pending draws no page when the panel had gone dark.
- T-Deck Pro: when ALT is the key that wakes the display, the next key types without ALT.
- T-Deck Pro: the firmware switches the supply of the mobile modem (GPIO41) on at every start and never uses the modem.
  Candidate, not decided; check first whether versions without modem feed their audio part from it.
- Whether the modems of the ESP32 boards can save more than continuous receive is a research question
  ([research/lora-modem-power.md](research/lora-modem-power.md)), no code before a decision.
- Release note: nodes that run `--lowpower` today get WiFi, display and GPS back after the update; name the commands.
