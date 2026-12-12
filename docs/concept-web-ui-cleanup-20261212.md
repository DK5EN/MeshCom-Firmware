# WEB-UI-02: web setup cleanup, page coherence, outgoing frames on the info page

Status: concept 2026-12-12; all decisions D1-D9 taken by the operator 2026-12-12 (section 8). One campaign together with TELE-WEB-02; more items to come. Execute with `/orchestrate-waves`
after the decisions are answered. Repo `~/WebDev/MeshCom-Firmware-DEV-Main`, branch `fork-dev`, base `7fb88e8d`.
Related: [`concept-tele-web-02-20261212.md`](concept-tele-web-02-20261212.md) (TELE-WEB-02, the telemetry card). Both touch
`sub_page_setup()`; run TELE-WEB-02 first or as wave 2 of this campaign.

All line numbers below are from `7fb88e8d` (read-only scouts, 2026-12-12) and will drift; re-locate with `grep -n`.

## 1. Goal

The setup page grew card by card and is hard to use: settings sit in the wrong card (gateway and RM security in
"IP Network", beeper and pins in "External Hardware"), pins are set in two places, values show more precision than
makes sense, and the info, WX, pins and mailbox pages do not follow the setup page. Target: one order of cards, one
place per setting, the same order on the read-only pages, and the info page shows what the node actually sends.

## 2. Findings in the code

| Area                                  | Today                                                                                                                                                                                                                              | Where                                                                                         |
| ------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------- |
| Setup page                            | `sub_page_setup()`, cards: Manual Command, Common, Firmware Update, MTU, Remote Admin, Web login, IP Network, Position, APRS, External Hardware (+ TELE-WEB-01 rows), Groups, Store node, Blocked, Config                          | `src/web_functions/web_functions.cpp:2995-3650`                                               |
| Via                                   | `node_via` (call, `--via <call>`) and `bVIA` (`--via on/off`, bit 0x4000 of `node_sset2`) are independent; `checkVia()` uses the call only when `bVIA` is on and the call is not empty                                             | `command_functions.cpp:802,4307-4330`, `via_functions.cpp:143-151`                            |
| TX power                              | number input, range from per-board macros `TX_POWER_MIN/MAX` (fallback -9..22, RAK MIN 2, T-Beam -4..20, Heltec V2 -4..15); T-Beam 1W hint                                                                                         | `web_functions.cpp:3032,4512-4522`, `configuration_default.h:110-114`, variants               |
| max. Voltage                          | `String(node_maxv, 3)`, setter 0..20 V                                                                                                                                                                                             | `web_functions.cpp:3064`, `command_functions.cpp:1626-1638`                                   |
| RM password                           | one input `ra_pw` (maxlength 14) + Set/Clear, `raSet()`                                                                                                                                                                            | `web_functions.cpp:3234-3252`, `mc.js:114-132`                                                |
| Web login pw                          | two inputs `wp_pw`/`wp_pw2`, client-side repeat check in `wpSet()`                                                                                                                                                                 | `web_functions.cpp:3257-3275`, `mc.js:192-196`                                                |
| KISS                                  | four switches in "IP Network" (ESP32, `!DISABLE_KISS_TCP`); TX, RxMeta and Auth have no effect while KISS/TCP is off; `--kiss auth on` without `--passwd` is accepted with a warning and clients are then admitted unauthenticated | `web_functions.cpp:3309`, `command_functions.cpp:3844-3930`, `kiss_functions.cpp:261,524,791` |
| Gateway, RM strict, low battery sleep | switches inside "IP Network"                                                                                                                                                                                                       | `web_functions.cpp:3313-3320`                                                                 |
| Position                              | `String(lat, 8)`; no ambiguity or precision reduction anywhere in `src/`                                                                                                                                                           | `web_functions.cpp:3331-3332`                                                                 |
| APRS symbol                           | "APRS Group" sets `symid` (symbol table), "APRS Symbol" sets `symcd`; placeholders swapped                                                                                                                                         | `web_functions.cpp:3352-3353`                                                                 |
| Sensors                               | toggles mixed with beeper, button, analog and 1-Wire in "External Hardware"; order BMP280, BME280, BME680, MCU811, INA226, INA226 transmit, AHT20, UV, Anemometer, SHT21                                                           | `web_functions.cpp:3360-3464`                                                                 |
| 1-Wire                                | one flag `bONEWIRE` starts both drivers, DS18x20 and DHT (`--dht 11                                                                                                                                                                | 22`, default 11); setup shows the DHT type read-only                                          | `command_functions.cpp:3603-3622`, `onewire_functions.cpp:14-32,89`, `web_setup.cpp:101` |
| Temperature swap                      | label "Temperature swap"                                                                                                                                                                                                           | `web_functions.cpp:3393,1653,3954`                                                            |
| Pins duplicated                       | 1-Wire, Button, Analog, Anemometer, Buzzer, Beep LED pins on the setup page and on the pins page (same params)                                                                                                                     | setup `:3366-3422`, pins `mc.js:292-470`, `pin_assign_json.h:85-90`                           |
| Beeper                                | ESP32 without T-Deck: time, emergency group, pins, on, alarm, active low, all in "External Hardware"                                                                                                                               | `web_functions.cpp:3372-3387`                                                                 |
| Store node                            | settings on the setup page (`ENABLE_MSGSTORE`), the mailbox page shows state only                                                                                                                                                  | setup `:3560-3597`, mailbox `:2805-2962`                                                      |
| DM filter                             | only `--nomsgall` (hides messages to "*"); no setting hides DMs addressed to other stations                                                                                                                                        | `command_functions.cpp:756-760`, `lora_functions.cpp:2314`                                    |
| WX page                               | rows BME(P)280, BME680, MCU811, BMP390/AHT20/SHT21/INA226 (if built), LPS33, 1-Wire, swap, readings; no UV and no anemometer row; setup has no BMP390/LPS33 toggle                                                                 | `web_functions.cpp:1615-1666`                                                                 |
| Info page                             | covers most switches; missing: via call, lat/lon/alt, name, symbol, groups, ext UDP IP, telemetry, auto update planning, temp offsets, wind calibration, beeper details, pins, the position text drop                              | `sub_page_info()` `web_functions.cpp:3837-4150`                                               |
| Outgoing frames                       | `PositionToAPRS()` returns the payload but writes shared buffers and the drop state; no telemetry builder, `sendTelemetry()` builds and sends in one go (state machine, `wxGustReset`, SOFTSER wipe)                               | `loop_functions.cpp:5689,6704-6995`                                                           |
| Note                                  | `loop_functions.h:149` declares `PositionToAPRS` with 15 parameters, the definition has 16 (co2); check in wave 1                                                                                                                  |                                                                                               |

## 3. Target layout of the setup page

Cards in this order (each a `collapsablecard`; "Station" open by default). Everything else stays as today unless
listed.

1. **Station:** Call-Sign; **Via** = switch plus call field in one row (switch off greys the field; switch on with an
   empty call is refused with a reason); Country; **TX Power** as a dropdown `TX_POWER_MIN..TX_POWER_MAX` in 1 dB
   steps ("22 dBm"), T-Beam 1W hint kept; Max Hop.
2. **Time:** UTC Offset, Timezone (POSIX TZ) with its hint.
3. **Display and power:** max. Voltage (2 decimals), **Voltage (show batt. voltage, not percent)** directly below,
   Display, Message wake, Charge LED, Low battery sleep (moved from IP Network), web theme and font, T-Deck block.
4. **Mesh and gateway:** Mesh, Gateway (moved from IP Network), MTU (the separate MTU card goes away).
5. **Firmware update:** as today, plus "Reboot into OTA Updater" (moved from Common).
6. **Remote Admin:** Remote management switch, **New password + Repeat** (as the web login card, same JS check),
   Set, Clear, status, RM strict security (moved from IP Network).
7. **Web login password:** unchanged.
8. **IP network:** SSID, WiFi password, fixed IP, subnet, gateway, DNS, NTP, Ethernet mode, ext UDP IP **with** its
   switch, AppLink, net console.
9. **KISS (new card, ESP32 without `DISABLE_KISS_TCP`):** KISS/TCP; below it KISS TX, KISS RxMeta, KISS Auth, which
   are disabled (greyed, not clickable) while KISS/TCP is off; KISS Auth is disabled with the hint "set the node
   password in Remote Admin first" while no node password is set. Firmware: `--kiss auth on` without a node password
   is refused (`cmdRefuse`) instead of warning (decision D6).
10. **Position:** latitude and longitude with 4 decimals (about 11 m), altitude; **Position precision** (decision D2);
    GPS; Track.
11. **APRS:** Operator Name, APRS Comment, **Symbol table** (`symid`, placeholder "/") and **Symbol** (`symcd`,
    placeholder "-"), labels fixed.
12. **Telemetry:** the TELE-WEB-02 card.
13. **Sensors** (only switches and sensor settings): BMP280, BME280, BME680, SHT21, AHT20, MCU811, INA226, INA226
    transmit, UV (LTR390), Anemometer with km/h per Hz; **1-Wire / DHT** subsection: switch "1-Wire (DS18B20, DHT11,
    DHT22)", DHT type select 11/22 (setter `--dht` exists); **Swap indoor/outdoor temp**; Indoor and Outdoor Temp
    Offset; Analog switch with factor, slope, offset. GPIO numbers are not on this card (pins page).
14. **Groups / Messaging:** the six groups, No MSG All, and the new DM filter switch (decision D1).
15. **Alarm / Beeper** (below Groups, because the emergency group belongs there): Beeper, Beeper alarm, alarm time,
    emergency group, active low. Beeper GPIO and LED GPIO only on the pins page (decision D3).
16. **Userbutton:** switch only (pin on the pins page).
17. **Blocked callsigns**, **Config backup / restore**, **Manual command** (moved to the end, decision D7).

Store node settings move to the mailbox page (section 5).

## 4. Read-only pages follow the setup order

- **Info page:** same sections in the same order as the setup cards; adds the missing values from section 2 (via
  call, position with the chosen precision, name, symbol, groups, ext UDP IP, telemetry lists and interval, auto
  update plan, temp offsets, wind calibration, beeper details, the position text drop line that `--info` already
  prints via `posTextInfoLine()`).
- **Outgoing frames on the info page:** two new rows "Position frame" and "Telemetry frame" showing the payload text
  (decision D5 picks "last sent" or "would send now"), with byte count and, for the position frame, which texts the
  100-byte budget dropped.
- **WX page:** same sensor order as the Sensors card, plus the missing rows UV (LTR390) and Anemometer, and 1-Wire
  shown as "1-Wire / DHT (DS18B20, DHT22 on GPIO n)" with the detected type. BMP390 and LPS33: switches per D8.
- **Pins page:** owns every GPIO number (1-Wire, Button, Analog, Anemometer, Buzzer, Beep LED, Board LED, Charge LED,
  GPIO control). The setup page links to it ("pins: see Pins page").

## 5. Mailbox page owns the store node settings

Move the store node block (mode select off/own/list/heard with its confirm, callsign list, hold time, slots, notify
sender, the RAM warning) from `sub_page_setup()` to `sub_page_mailbox()`, above the status chips, same params and
handlers (`web_setup.cpp:694-739`). Only under `ENABLE_MSGSTORE`.

## 6. Firmware changes (beyond markup)

| Item                   | Change                                                                                                                                                                                                                                                                                                                                                         | Persisted?                                                          |
| ---------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------- |
| KISS auth guard        | `--kiss auth on` refused without a node password (D6)                                                                                                                                                                                                                                                                                                          | no                                                                  |
| Position precision     | new setting, applied in `PositionToAPRS()` (and the Track frame) to own positions only, fixed and GPS (D2)                                                                                                                                                                                                                                                     | yes                                                                 |
| DM filter              | new setting, hides DMs addressed to other calls on display, app and web; relay unchanged (D1)                                                                                                                                                                                                                                                                  | yes                                                                 |
| Outgoing frame preview | decided D5 b: side-effect-free builders split out of `PositionToAPRS()` (no drop-state record, no Serial marker, no shared buffers) and `sendTelemetry()` (frame text per step without `wxGustReset`, SOFTSER wipe or state advance); the send paths call the same builders, proven byte-identical by a golden test of the payloads before and after the split | no                                                                  |
| Combined via setter    | optional: web param `viaset` = `on                                                                                                                                                                                                                                                                                                                             | CALL`/`off` in one call, so the switch and the call cannot disagree | no  |

A new persisted setting touches `src/meshcom_settings.h` (X-macro), `src/settings_schema.h` (descriptor),
`config_json.h` (import/export range), `src/nrf52/ble_settings_v1.cpp` (nRF52 BLE copy), the settings member gate
`test/test_settings_members` and the migration fixtures. Check `FLASH_STRUCT_VERSION` rules before adding members
(the `node_webhost` comment in `meshcom_settings.h` says the layout must not shift).

## 7. Waves and file ownership

`web_functions.cpp` is about 4,900 lines and every item touches it, so parallel writers would collide. Building block
first:

| Wave | Content                                                                                                                                                                                                                                                                                    | Writers (Sonnet, medium)                                                                                                                           |
| ---- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ | -------------------------------------------------------------------------------------------------------------------------------------------------- |
| 0    | Mechanical split of `web_functions.cpp` by page: `web_page_setup.cpp`, `web_page_info.cpp`, `web_page_wx.cpp`, `web_page_pins.cpp`, `web_page_mailbox.cpp` (no behaviour change; `test_web_diff` goldens and `extract_live.py` updated; byte-identical HTML proven by the web diff corpus) | 1 writer; orchestrator owns `platformio.ini`, `test/test_web_diff/live/*`                                                                          |
| 1    | Firmware items of section 6 (KISS guard, precision, DM filter, frame preview), each with host tests                                                                                                                                                                                        | 2 writers: A `command_functions.cpp` + new pure headers + tests; B `loop_functions.cpp` (precision in the position builder, frame preview) + tests |
| 2    | Setup page re-layout (section 3), `mc.js` additions (RM repeat check, via row, KISS dependencies, TX power select), `mc.css` if needed                                                                                                                                                     | A `web_page_setup.cpp`; B `mc.js` + `tools/webgui_*_test.js`                                                                                       |
| 3    | Read-only pages (section 4, 5): info, WX, pins, mailbox                                                                                                                                                                                                                                    | A `web_page_info.cpp`; B `web_page_wx.cpp` + `web_page_pins.cpp`; C `web_page_mailbox.cpp`                                                         |
| 4    | TELE-WEB-02 card if not done before (own concept file)                                                                                                                                                                                                                                     | per that file                                                                                                                                      |

Gate per wave: `tools/regression.sh --changed`, advisor (Opus, medium) plus a UI lens for waves 2 and 3, full gate
`--stage 1,2` at the end. Flash budget: RAK4631 is at 86.7 % flash; measure per wave (static figures).

## 8. Decisions

Decided by the operator 2026-12-12:

- **D1 DM filter: decided, others' DMs everywhere.** New persisted switch "Show only my own DMs" in Groups; DMs
  addressed to other calls are not shown on display, app (BLE/App Link) and web; relaying is unchanged.
- **D2 Position precision: decided, rounding to steps.** Exact, 0.01', 0.1', 1', 10' (persisted setting); wire format
  unchanged; applies to fixed and GPS positions and to the Track frame.
- **D5 Frame preview: decided, "what would go out now".** Needs the builder split of section 6; risk is the beacon
  path, so wave 1 B starts with a golden test that pins today's position and telemetry payloads for a set of inputs
  (red-before not applicable: it must stay green through the refactor) and only then splits.
- **D6 KISS auth: decided, firmware refuses** `--kiss auth on` without a node password (console, app, web); the web
  greys the switch until a password is set.

Decided in the interview of 2026-12-12:

- **D3 Beeper: decided 2026-12-12, A.** Behaviour (on, alarm, alarm time, emergency group, active low) in the card
  "Alarm / Beeper" below Groups; beeper GPIO and LED GPIO only on the pins page.
- **D4 GPIO numbers: decided 2026-12-12, B.** All pin numbers only on the pins page; the setup page shows a hint
  "Pins: see page Pins" in the Sensors and Alarm / Beeper cards.
- **D5 Frame preview:** a) last sent frame per type, with time (exact, small, no refactor) or b) "would send now"
  (needs a side-effect-free builder split out of two central functions). Proposal: a.
- **D6 KISS auth:** firmware refuses `--kiss auth on` without a node password (proposal), or only the web blocks it?
- **D7 Manual command: decided 2026-12-12, B.** Move the card to the end of the setup page, after Config backup /
  restore. A web console with the node's answer is a separate task, not part of this campaign.
- **D8 BMP390 / LPS33: decided 2026-12-12, B.** Correction to section 2: neither is auto-detected; both have console
  toggles (`--lps33 on/off`, RAK only via `#define LPS33`; `--390 on/off` under `ENABLE_BMP390`, which no board build
  sets today). The Sensors card gets a switch per sensor under the same build guard: LPS33 on RAK4631, BMP390 only
  where `ENABLE_BMP390` is built. Check whether `--lps33` applies at once or after a restart and word the hint so.
- **D9 Order: decided 2026-12-12.** One campaign for everything, in sequence: this concept and TELE-WEB-02
  ([`concept-tele-web-02-20261212.md`](concept-tele-web-02-20261212.md)) become one campaign, and more items will be added by the operator before
  it starts. TELE-WEB-02 runs as a wave after the file split (wave 0), so the card is written once, in
  `web_page_setup.cpp` and in its final card position. The TELE-WEB-01 card-title bug on `fork-dev` (`7fb88e8d`)
  stays until that wave; do not cut a `fork-nightly` release from this state without fixing it first.

## 9. Acceptance

- Every setting reachable before is reachable after (inventory list per wave: setup params before vs after,
  `producer_match_lint.py` clean).
- Each read-only page lists its sections in the setup order.
- Browser check on DK5EN-98 from the start page (no deep links): each card at 1280 px and narrow width; no setting
  saved on the production gateway without the operator's OK.
- KISS: switches disabled while KISS/TCP is off; auth refused without a password (host test, red before).
- Precision: host test of the rounding per step and hemisphere; the position frame on the info page shows the
  coarse value.
- Full host gate green; flash on RAK4631 within budget.
