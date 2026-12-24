# Can the LoRa modem on the ESP32 boards use less power?

Research, 2026-12-24. For solar nodes that relay and must keep hearing their neighbours. Nothing was measured on our own
boards for this document. Every number is marked:

- **data sheet**: typical value from the manufacturer
- **third party**: measured by somebody else, on their board and settings
- **estimate**: calculated here

## Answer

**There is no hidden big saving in the modem itself. Continuous receive with the internal DC-DC converter is already the
right setting, and the firmware uses it.** The savings that remain are specific to a board or concern transmitting.

**The premise needs a correction.** The RAK4631 does not have a more economical modem. It has the same SX1262 as the
Heltec V3 and most of our ESP32 boards, in the same mode: 4.6 mA in receive (data sheet). The difference between the boards
is the processor and the rest of the board. Only three groups of ESP32 boards really have a hungry radio:

| Group                                                                   | Receive current of the radio part                                             |
| ----------------------------------------------------------------------- | ----------------------------------------------------------------------------- |
| SX1276/SX1278: T-Beam (old), T-LoRa V2.1, Heltec V2, RA-01              | 12.4 mA at 433 MHz and 250 kHz bandwidth (data sheet)                         |
| Modules with their own receive amplifier: E22-400M30S and relatives     | 14 mA, range 12 to 16 (module manual)                                         |
| Heltec V4 for 868/915 MHz (front end with receive amplifier), T-Beam 1W | V4.3: about 8 mA on top of the SX1262 (third party). T-Beam 1W: not separated |

### What is worth doing, in this order

| Rank | Measure                                                         | Boards                         | Saving                                                                                          | Share of the node                                     | Cost                                                                               |
| ---- | --------------------------------------------------------------- | ------------------------------ | ----------------------------------------------------------------------------------------------- | ----------------------------------------------------- | ---------------------------------------------------------------------------------- |
| 1    | Switch the external receive amplifier to bypass                 | Heltec V4.3, 868/915 MHz       | 7.8 to 8.3 mA (third party)                                                                     | About 60 % (12.8 to 4.5 mA, third party, MeshCore)    | Range at quiet sites, amount unknown. At noisy sites little or none                |
| 2    | Use an SX1262 board instead of an SX1276 board for a solar site | T-Beam, T-LoRa V2.1, V2        | About 6 to 8 mA (estimate from data sheets)                                                     | About a third once light sleep works there (estimate) | New hardware. No software replacement exists                                       |
| 3    | Lower the transmit power where the link allows it               | All                            | 22 to 17 dBm: 0.7 mA on average, 1.1 mA together with rank 4 (estimate at 2 % airtime)          | 4 to 8 % of a Heltec V3 in low power (estimate)       | 5 dB less transmit range                                                           |
| 4    | Use the library's PA table for settings below 21 dBm            | SX1262 boards without extra PA | 10 to 24 mA while sending at the same output (third party), 0.2 to 0.5 mA on average (estimate) | 1 to 4 % (estimate)                                   | Up to 0.5 dB output (third party). Board matching may differ, so measure per board |
| 5    | Leave `--setboostedgain` off (it is off by default)             | SX1262, SX1268                 | 0.7 mA (data sheet)                                                                             | 4 to 5 % (estimate)                                   | Up to 3 to 4 dB of sensitivity, see below                                          |

**Not recommended: receive duty cycle and listening by CAD** (channel activity detection). With our 8-symbol preamble they
save nothing safely. A longer preamble would have to come from every sender in the network first.

### Three larger items outside the modem

These came up while checking the premise. On a Heltec V3 the first one is worth more than ranks 3 to 5 together.

1. **The awake window of `--lowpower`.** After each light sleep of at most 1 s the ESP32 stays awake for 250 ms so that
   Bluetooth can advertise (`src/esp32/lowpower_relay.h:30-31`). That is 20 % of the time at 28 to 43 mA (data sheet), so
   **about 6 to 9 mA on average (estimate), more than the modem**. When Bluetooth is off, the window has no purpose.
2. **The nRF52840 runs on its linear regulator.** Neither our code nor the Arduino core switches on the DC-DC converter of the
   processor. MeshCore does this on the RAK4631. Not to be confused with the DC-DC converter of the SX1262, which is on.
3. **The T-Beam 1W is not a solar board.** Its receive share was read as about 250 mA at 7.2 V
   (`docs/tbeam1w-pa-calibration-20261202.md:32`). The SX1262 is about 2 % of that.

## Where the current goes: Heltec V3 against RAK4631

Same modem, same regulator setting, same gain setting. The modem part is equal, everything else is not.

| Part                         | Heltec V3 with `--lowpower`                 | RAK4631                                       | Kind                              |
| ---------------------------- | ------------------------------------------- | --------------------------------------------- | --------------------------------- |
| SX1262, continuous receive   | 4.6 mA                                      | 4.6 mA                                        | data sheet, 125 kHz bandwidth     |
| Oscillator (TCXO)            | 0 to 1.5 mA                                 | 0 to 1.5 mA                                   | data sheet, "nominal", not in 4.6 |
| Processor awake              | 28 to 43 mA for 20 % of the time: 6 to 9 mA | Sleeps between tasks, a few mA only when busy | data sheet and estimate           |
| Processor in light sleep     | 0.24 mA for 80 % of the time: 0.2 mA        | A few µA                                      | data sheet and estimate           |
| Sending, 2 % airtime, 22 dBm | 2.1 to 2.6 mA                               | 2.1 to 2.6 mA                                 | estimate                          |
| Regulator, USB chip, LEDs    | Not known                                   | Not known                                     | measure                           |
| **Sum**                      | **About 13 to 18 mA**                       | **About 7 to 9 mA plus the unknown parts**    | estimate                          |

Without `--lowpower` the processor of the Heltec V3 runs at 240 MHz. The data sheet gives 33 to 66 mA for typical one-core
load and idle, without WiFi. The modem is then roughly a tenth of the node, and no modem setting is noticeable.

Third-party figures with other firmware support this split:

| Firmware                                       | Heltec V3 repeater | RAK4631 repeater | Difference |
| ---------------------------------------------- | ------------------ | ---------------- | ---------- |
| MeshCore power saving build (EasySkyMesh 14.1) | 10 mA              | 5.0 mA           | 5 mA       |
| MeshCore low power build (dt267, v1.18)        | 3.82 mA            | 2.21 mA          | 1.6 mA     |

The second row has the same radio settings on both boards (power saving gain, duty cycle on). **The remaining 1.6 mA is
therefore board and processor, not the modem.** Both authors use other LoRa settings than we do, so the absolute values do
not carry over to MeshCom.

## All levers

| Lever                                | Saving                                                          | Cost                                                               | Boards                            | Effort                                   | Verdict                          | Source       |
| ------------------------------------ | --------------------------------------------------------------- | ------------------------------------------------------------------ | --------------------------------- | ---------------------------------------- | -------------------------------- | ------------ |
| DC-DC instead of LDO                 | 4.2 mA (8.8 to 4.6)                                             | None                                                               | SX126x                            | None                                     | Already active everywhere        | S1, code     |
| Power saving gain instead of boosted | 0.7 mA (5.3 to 4.6). Third party: up to 0.5 mA                  | Up to 3 to 4 dB                                                    | SX126x                            | None, command exists                     | Default. Keep for solar          | S1, S9       |
| Bypass of the external amplifier     | 7.8 to 8.3 mA                                                   | Sensitivity at quiet sites                                         | Heltec V4.3 868/915               | Small: detect the front end, drive GPIO5 | Do it, after a test              | S7, S8, S9   |
| Front end off in receive             | More than bypass                                                | Node is deaf or nearly deaf                                        | V4, E22, T-Beam 1W                | -                                        | No                               | S7           |
| RxDutyCycle at preamble 8            | 0 with the library's rule. About 1 mA with forced short windows | Lost frames, weak ones first                                       | SX126x                            | Medium                                   | No                               | S3, S10, S11 |
| RxDutyCycle at preamble 16           | About 1.1 mA in receive, 1.0 mA after own longer frames         | 66 ms more per frame, about 7 % more airtime. Old nodes are missed | SX126x, whole network             | Large                                    | No                               | S3, S8       |
| RxDutyCycle at preamble 32           | About 2.4 mA in receive, 2.0 mA after own longer frames         | 197 ms more per frame, 21 % more airtime. Old nodes are missed     | SX126x, whole network             | Large                                    | No                               | S3, S6       |
| CAD loop run by the processor        | Negative                                                        | The ESP32 must wake every 2 to 3 symbols, about 20 ms (estimate)   | All                               | Large                                    | No                               | S2           |
| SX127x: CAD or single receive        | Small in the radio, lost again in the processor                 | Lost frames                                                        | SX127x                            | Large                                    | No                               | S2           |
| SX127x: lower amplifier current      | 0.7 mA above 779 MHz, nothing at 433 MHz                        | Sensitivity                                                        | SX127x at 868                     | Small                                    | Not useful for 433 MHz           | S2           |
| Warm sleep between windows           | 4.6 mA to about 1 µA while asleep                               | Deaf while asleep. This is what RxDutyCycle does                   | SX126x                            | -                                        | See RxDutyCycle                  | S1           |
| PA table for equal output            | 10 to 24 mA while sending                                       | Up to 0.5 dB, matching differs per board                           | SX1262, not T-Beam 1W, not V4 868 | Small, but one test per board            | Worth a test                     | S4           |
| Lower transmit power                 | 36 mA while sending (22 to 17 dBm), 57 mA with the table        | 5 dB                                                               | All                               | None, command exists                     | Tell operators                   | S4           |
| Current limit (OCP)                  | None                                                            | A lower limit cuts output                                          | All                               | -                                        | It is a protection, not a saving | S1           |
| Lower TCXO voltage                   | Not known, small at best                                        | Oscillator may not start                                           | SX126x with TCXO                  | -                                        | No                               | S1           |
| Standby by RC instead of crystal     | 0.2 mA, only for milliseconds                                   | None                                                               | SX126x                            | None                                     | Already active                   | S1, code     |
| Wake by DIO1 or DIO0                 | Lets the processor sleep, does not change the radio             | None for the radio                                                 | All                               | Pins of 32 and higher need other code    | Part of `--lowpower`             | code         |

The average values for duty cycle and transmit power use our own log statistics: a node sends 2.0 % of the time and hears
frames 10.8 % of the time (`docs/research/lora-bytes/02-corpus-stats.md`, section 7). Busy relays send up to 5 %; all
transmit savings grow in proportion.

## Why duty cycled receive does not fit

**How it works.** The SX126x can switch by itself between a short listening window and sleep. A frame is caught only if its
preamble lasts long enough to fall into a window. So the sleep time is bought with the sender's preamble.

**What we send.** SF11, 250 kHz, CR 4/6, **preamble 8 symbols** in every country profile
(`src/country_profile.cpp:72-88`, `src/configuration_global.h:265`). One symbol is 8.192 ms, the preamble 66 ms.

**What the library needs.** `startReceiveDutyCycleAuto()` in RadioLib 7.6.0 requires 8 symbols per detection from SF7 up and
sleeps for the preamble minus 16 symbols:

| Sender preamble | Sleep per cycle              | Time asleep | Saved in receive, channel 11 to 13 % busy | Frame gets longer by |
| --------------- | ---------------------------- | ----------- | ----------------------------------------- | -------------------- |
| 8 (today)       | None: plain receive          | 0 %         | 0                                         | 0                    |
| 16              | None with the library's rule | 0 %         | 0                                         | 66 ms                |
| 16              | With shorter windows (dt267) | 28 %        | About 1.1 mA (estimate)                   | 66 ms                |
| 32              | 16 symbols, 125 ms net       | 61 %        | About 2.4 mA (estimate)                   | 197 ms               |

Forcing 3 symbols per detection at preamble 8 gives 10 ms of real sleep in a 49 ms cycle: 21 %, about 1 mA (estimate). Three
symbols are too few to find weak frames reliably, and these are the ones a relay exists for.

**What speaks against a longer preamble:**

- **It only works when all senders have it.** A sleeping receiver misses frames from every node with old firmware. A node
  that listens continuously would still understand the long preamble; that direction is the harmless one, but Meshtastic
  users reported lost contact between old and new nodes after a preamble change (S6, cause never found).
- **We went the other way on purpose.** `v4.40a.12.02` retired the only profile with 32 symbols.
- **The channel pays.** Preamble 32 raises sent airtime by 21 % (1703 to 2059 s per day, our logs). For short
  acknowledgements it is 63 % (313 to 510 ms). In a flooding network every relay repeats this cost.
- **Own sending eats part of it:** about 0.4 mA of the 2.4 mA at 22 dBm (estimate).
- **MeshCom 5 frames** also use 8 symbols, at a different spreading factor (`src/mc5_seq.h:254`).
- **The firmware reads the chip while receiving** (noise level, interrupt flags). An SPI access wakes a sleeping SX126x (data
  sheet: falling edge of its select line) and disturbs the cycle. These places would have to be changed.
- **After a detection the chip limits its waiting time.** A wrong window length cuts frames; that happened to dt267: "long
  messages were often lost", fixed a month later (S8).

**What others found:**

- **Meshtastic** introduced 16 symbols to gain sleep time. Today its code calls plain continuous receive and explains that
  the duty cycle "would sleep through nothing" at this preamble (S5).
- **MeshCore** sends 32 symbols up to SF8 and 16 above. The main firmware still receives continuously.
- **MeshCore low power build (dt267)** is the positive example: a Heltec V3 repeater went from 7.8 to 4.9 mA, and its author
  reports no lost packets. This first version ran at SF5 to SF8 only, with preamble 32. At SF11 and 250 kHz the current
  version still listens 72 % of the time (MeshCore sends 16 symbols there).
- **RAK forum:** a RAK4631 with 2 symbols receive and 6 symbols sleep was suggested for preamble 8. The user in that thread
  heard about half of the messages with duty cycle and all of them with continuous receive (S10). No fix was found.
- **Our own note** in `docs/archive/issue-962-deepsleep-verdict.md:228` quotes about 6 mA for a RAK4631 with duty cycle and four
  chatting nodes. That is no better than continuous receive.

## The other levers in detail

### Boosted gain

- **Saving:** 5.3 against 4.6 mA (data sheet). The comment in the nRF52 library says "~2mA for around ~3dB"; the data sheet
  contradicts the 2 mA.
- **Cost in dB is not certain.** The data sheet lists -137 dBm boosted and -133 dBm power saving at SF12 and 125 kHz, but with
  different antenna wiring. The 4 dB are therefore an upper limit for the gain setting alone.
- **It depends on the site.** Where noise from outside dominates, which is common at 433 MHz, the difference shrinks.
- **Advice:** off for solar nodes, on for a node with a weak important neighbour. 0.7 mA is a cheap price for a lost link.
- **Gap:** `--setboostedgain` is missing on some boards. The guard in `src/commands/cmd_radio.cpp:80` and `:561` tests
  `SX126X_V3`, while the variants define `SX126x_V3` (E22 S3 boards, EoRa S3), and it leaves out `SX1262_V4` (Heltec V4).

### Heltec V4 front end

- **Only the 868/915 MHz board has it.** The 433 MHz board has no PA according to `src/esp32/pa_control.h:6`; Heltec sells it as
  "low-power version".
- **Two different chips.** V4.2 has a GC1109: its receive amplifier cannot be bypassed by software. V4.3 has a KCT8103L: GPIO5
  high selects bypass.
- **Measured by others on V4.3:** 12.78 mA with amplifier, 4.52 mA without (dt267). 13 against 5.5 to 5.8 mA (EasySkyMesh).
- **Defaults elsewhere:** Meshtastic has the amplifier on, and bypasses it while the processor sleeps. MeshCore has it off,
  according to Heltec.
- **Suspected defect, from reading the code, not tested:** our firmware drives GPIO 7, 2 and 46 only
  (`src/esp32/pa_control.cpp:11-32`). On V4.3 the mode pin is GPIO5, and nothing in the V4 variant drives it. On that board
  both the receive mode and the transmit path are then undefined. This matters more than the power question.

### PA table

- **Today** all boards with RadioLib 7.6.0 use the full PA size for every power setting (`src/rf_pa.h`, `optimize = false`). Only
  the T-Deck Pro uses the table.
- **Measured by the RadioLib author** on one SX1262 module at 3.3 V, current of the module while sending:

| Setting | Full PA (today)  | Table            | Difference |
| ------- | ---------------- | ---------------- | ---------- |
| 10 dBm  | 61 mA, 10.4 dBm  | 37 mA, 10.0 dBm  | 24 mA      |
| 14 dBm  | 81 mA, 14.0 dBm  | 57 mA, 14.0 dBm  | 24 mA      |
| 17 dBm  | 96 mA, 16.8 dBm  | 75 mA, 16.9 dBm  | 21 mA      |
| 20 dBm  | 117 mA, 19.8 dBm | 107 mA, 19.7 dBm | 10 mA      |
| 22 dBm  | 132 mA, 21.0 dBm | 132 mA, 21.1 dBm | 0          |

- **No gain at our default of 22 dBm** (`src/configuration_default.h:106`).
- **The data sheet warns** that these settings need matching made for them. The table is a compromise found on one board.
- **Not for T-Beam 1W and Heltec V4 868:** there the SX1262 drives a second PA. The caps of the T-Beam 1W are calibrated with the
  full PA setting (TBEAM1W-PWR-01 and -02).

### SX1276 boards

- 12.4 mA at 433 MHz and 250 kHz, 11.1 mA above 779 MHz (data sheet). The chip has no DC-DC converter and no automatic duty cycle.
- RadioLib sets the amplifier boost bit, but it affects only the input above 779 MHz.
- The saving is in the processor: light sleep with a wake by DIO0. The line is on GPIO 26 and stays high until the frame is
  read, so it suits a level wake. The node would then need about 19 to 21 mA, some 60 % of it the radio (estimate).

### E22 modules with amplifier

- The receive amplifier sits behind RXEN. Low means no receive path, not bypass. There is no software lever.
- The E22-400M22S without the large PA needs 4.8 or 6.5 mA, depending on the edition of the manual. For a solar node it is the better module.

## Facts per board

"Default start" means `radio.begin(433.175)` in `src/esp32/esp32_main.cpp:1438`. RadioLib then uses the DC-DC converter, TCXO
1.6 V, DIO2 as antenna switch and standby by RC oscillator. All SX126x boards receive continuously and use power saving gain
unless the operator switches it. The nRF52 boards use the library SX126x-Arduino, also with the DC-DC converter.

| Board                              | Chip                   | TCXO                         | Extra RF parts and control                                 | Interrupt pin | Where                                                   |
| ---------------------------------- | ---------------------- | ---------------------------- | ---------------------------------------------------------- | ------------- | ------------------------------------------------------- |
| RAK4631                            | SX1262                 | Library default 3.3 V        | DIO2 switch, RXEN on 37 held as antenna switch supply      | 47            | `src/nrf52/api_functions.cpp:205-221`                   |
| Heltec T114, T-Echo                | SX1262                 | Library default 3.3 V        | DIO2 switch                                                | 20            | `src/nrf52/api_functions.cpp:43-59`, `:101-117`         |
| FakeTec V4                         | SX1262                 | 1.8 V                        | RXEN on P0.17, held as antenna switch supply               | 10            | `src/nrf52/api_functions.cpp:161-176`                   |
| Heltec V3, Wireless Stick, Tracker | SX1262                 | 1.6 V                        | None                                                       | 14            | `variants/heltec_wifi_lora_32_V3/configuration.h:12-71` |
| Heltec V4                          | SX1262                 | 1.6 V                        | 868/915: front end, GPIO 7, 2, 46 driven, GPIO5 not driven | 14            | `variants/heltec_wifi_lora_32_V4/platformio.ini:31-34`  |
| E290, E213, Wireless Paper         | SX1262                 | 1.8 V                        | None                                                       | 14            | `src/esp32/esp32_main.cpp:1456-1464`                    |
| T-Beam SX1262 / SX1268             | SX1262 / SX1268        | 1.6 V or crystal             | None                                                       | 33            | `variants/ttgo_tbeam_SX1262/configuration.h:81`         |
| T-Beam Supreme                     | SX1262                 | 1.6 V                        | Own supply rail ALDO3                                      | 1             | `src/esp32/esp32_pmu.cpp:157-159`                       |
| T-Beam 1W                          | SX1262 and PA/LNA      | 1.6 V                        | GPIO40 supply, GPIO21 amplifier on in receive, off in send | 1             | `src/esp32/esp32_main.cpp:2521-2544`                    |
| T-Deck, T-Deck Plus                | SX1262                 | 1.6 V                        | None                                                       | 45            | `variants/t_deck/configuration.h:81`                    |
| T-Deck Pro                         | SX1262, RadioLib 7.1.2 | 1.6 V                        | None                                                       | 5             | `variants/t_deck_pro/configuration.h:75`                |
| T5 e-paper                         | SX1262, RadioLib 7.1.2 | 2.4 V                        | None                                                       | not checked   | `src/t5-epaper/peri_lora.cpp:141`                       |
| T3-S3, T-Connect Pro               | SX1262                 | 1.6 V                        | None                                                       | 33 / 45       | `variants/LilyGo_T3_S3_V1_3/configuration.h:35`         |
| T-ETH-Elite                        | SX1262                 | 1.8 V                        | None                                                       | 8             | `src/esp32/esp32_main.cpp:1429-1435`                    |
| E22 DevKit boards                  | SX1268 or SX1262 (E22) | 1.6 V, module asks for 1.8 V | RXEN and TXEN driven by the library                        | 33 on classic | `src/esp32/esp32_main.cpp:2428-2432`                    |
| esp32-loraprs-e22                  | SX1268 (E22)           | 1.6 V                        | RXEN 32 and TXEN 33 defined, see note                      | 12            | `variants/esp32-loraprs-e22/configuration.h:69-73`      |
| EoRa S3                            | SX1268                 | 1.6 V                        | DIO2 switch                                                | 33            | `src/esp32/esp32_main.cpp:1448-1454`                    |
| T-Beam, T-LoRa V2.1, Heltec V2     | SX1276 family          | -                            | None                                                       | DIO0 on 26    | `variants/ttgo_tbeam/configuration.h:17-27`             |
| esp32-loraprs-ra01                 | SX1278 (RA-01)         | -                            | None                                                       | DIO0 on 14    | `variants/esp32-loraprs-ra01/configuration.h:13-71`     |

Notes:

- **No board uses an SX1280.** `BOARD_E220` (LLCC68) exists in the code, but no variant builds it.
- **T-Beam 1W and light sleep:** GPIO21 must stay high while the processor sleeps, otherwise the node goes deaf.
- **esp32-loraprs-e22, from reading the code, not tested:** the call that hands RXEN and TXEN to the library is limited to
  `BOARD_E22`, `BOARD_E220` and `BOARD_E22_S3`. This variant defines `BOARD_E22_LORAPRS`, so its two pins are not driven.
- **What stays on in light sleep:** the SX1262 with its oscillator and any external amplifier. That is intended, otherwise
  nothing could wake the node. The Heltec V3 wakes by level on DIO1 (`src/esp32/lowpower_relay.cpp:254-266`).

## What must be measured

No current has been measured on any of our boards so far. Without that, ranks 3 to 5 and the 6 to 9 mA of the awake window stay
estimates.

**Instrument:** a power profiler that feeds the battery connector and records at 1 kHz or faster, for example a Nordic PPK2 (up
to 1 A) or a Joulescope. A USB meter is not suitable: it includes charger and USB chip and averages badly over light sleep. An
INA226 sensor on the node itself is not suitable either, it keeps the node awake. Battery connector at 3.8 V, no USB cable.

| No. | Question                                    | Test                                                                                                                                       | Decides                         |
| --- | ------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------ | ------------------------------- |
| 1   | How is the current of a node split?         | Heltec V3 and RAK4631: normal, `--lowpower`, and with the radio in sleep. 10 minutes each, no traffic. The difference is the radio         | Whether the modem matters       |
| 2   | What does the awake window cost?            | Heltec V3 `--lowpower`: average with 250 ms and with 0 ms, Bluetooth off                                                                   | Largest expected saving         |
| 3   | What does boosted gain cost and give?       | Current with the command on and off. Sensitivity: sender with step attenuator, 200 frames per 1 dB step, compare the level for 10 % loss   | Advice for solar nodes          |
| 4   | Does the V4.3 bypass work in MeshCom?       | V4.3 868 board: read GPIO2 at start, measure the level of GPIO5, then current and frame loss with GPIO5 high and low. Quiet and noisy site | Rank 1 and the suspected defect |
| 5   | Is the PA table safe on our boards?         | Output into a power meter through an attenuator, current while sending, at 10, 14, 17, 20 and 22 dBm. Harmonics once per board type        | Rank 4                          |
| 6   | Only if duty cycle is ever considered again | Two receivers side by side, one continuous, one with duty cycle. 1000 frames per preamble of 8, 16 and 32, at strong and at weak level     | Lost frames, not current        |

Conducted tests use attenuators and at most 2 dBm on the air, as the bench rules say. Test 5 runs into a dummy load.

## Limits of this research

- The SX1262 currents are for 125 kHz. The data sheet has no value for 250 kHz. The SX1276 rises by 0.9 mA from 125 to 250 kHz;
  a smaller increase is possible on the SX1262 as well.
- The data sheet used is revision 1.2 of June 2019. Newer revisions could not be downloaded. RadioLib quotes revision 2.1.
- The third-party measurements come from the authors of the respective firmware. None states the instrument.
- Semtech's application notes on duty cycle and CAD (AN1200.36, AN1200.48) could not be opened. The minimum number of symbols
  comes from RadioLib, not from Semtech.
- No receive current was found for the GC1109 (V4.2) or the T-Beam 1W amplifier.
- ESPHome and the LoRa APRS firmwares contribute little: the APRS iGate and tracker receive continuously with boosted gain,
  the ESPHome component offers sleep, but no duty cycle was found in its main source file.

## Sources

Read on 2026-12-24.

| No. | Source                                                                                                                                                                                                                                                                                    |
| --- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| S1  | Semtech SX1261/2 data sheet rev. 1.2, tables 3-5, 3-6, 3-8, sections 4.1.4, 9.6, 13.1.7, 13.1.14: <https://cdn.sparkfun.com/assets/6/b/5/1/4/SX1262_datasheet.pdf>                                                                                                                        |
| S2  | Semtech SX1276/77/78/79 data sheet rev. 4, receive current and CAD tables: <https://cdn-shop.adafruit.com/product-files/3179/sx1276_77_78_79.pdf>                                                                                                                                         |
| S3  | RadioLib 7.6.0, `SX126x.cpp:478-551` (duty cycle), `SX1262.h:48` (defaults), in `.pio/libdeps`: <https://github.com/jgromes/RadioLib>                                                                                                                                                     |
| S4  | RadioLib PA measurement, log `compare_sx1262_4/rlb_2026_01_09_114416.log`: <https://github.com/radiolib-org/power-tests>, discussion: <https://github.com/jgromes/RadioLib/issues/1628>                                                                                                   |
| S5  | Meshtastic `SX126xInterface.cpp`, `RadioInterface.h`, `LoRaFEMInterface.cpp`, branch develop: <https://github.com/meshtastic/firmware>                                                                                                                                                    |
| S6  | Meshtastic, contact lost after preamble change: <https://github.com/meshtastic/firmware/issues/2313>, test of continuous receive: <https://github.com/meshtastic/firmware/pull/2342>                                                                                                      |
| S7  | Heltec, control pins of the front end: <https://wiki.heltec.org/news/lna/lna>                                                                                                                                                                                                             |
| S8  | MeshCore low power build, currents and duty cycle: <https://github.com/dt267/MeshCore-Low-Power-Firmware-For-Heltec-V3-V4>, first version: <https://github.com/dt267/MeshCore-Low-Power-Firmware/releases/tag/MeshCore-low-power-v1.17.dev_0816>, fix: same address with `v1.17.dev_1004` |
| S9  | EasySkyMesh, currents: <https://newreleases.io/project/github/IoTThinks/EasySkyMesh/release/PowerSaving14.1>                                                                                                                                                                              |
| S10 | RAK forum, lost messages with duty cycle: <https://forum.rakwireless.com/t/rxdutycycle-mode-debugging/15175>                                                                                                                                                                              |
| S11 | MeshCore, longer preamble: <https://github.com/meshcore-dev/MeshCore/pull/1954>, main firmware: <https://github.com/meshcore-dev/MeshCore>                                                                                                                                                |
| S12 | Espressif ESP32-S3 data sheet 2.2, tables 5-9 and 5-10: <https://www.espressif.com/sites/default/files/documentation/esp32-s3_datasheet_en.pdf>. ESP32: <https://www.espressif.com/sites/default/files/documentation/esp32_datasheet_en.pdf>                                              |
| S13 | Ebyte E22 manual 1.10: <https://cdn.hackaday.io/files/1614916909230944/E22_Usermanual_EN_v1.10.pdf>, E22-400M22S manual 1.20: <https://cdn.hackaday.io/files/1614916909230944/E22-400M22S_Usermanual_EN_v1.20.pdf>                                                                        |
| S14 | LoRa APRS iGate and tracker, `lora_utils.cpp`: <https://github.com/richonguzman/LoRa_APRS_iGate>, <https://github.com/richonguzman/LoRa_APRS_Tracker>. ESPHome: <https://esphome.io/components/sx126x/>                                                                                   |
