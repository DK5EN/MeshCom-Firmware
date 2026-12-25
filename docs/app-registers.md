# Settings registers for the phone app: `--getset`

**The app can ask the node for about 60 settings that until now only the web page showed. It asks one topic at a time with `--getset <topic>` and gets one or two JSON packets. Nothing changes for apps that do not ask.**

- **State:** 2026-12-25, not in a release yet. The official firmware does not have it.
- **Checked:** all topics over Bluetooth on a Heltec V3, 14 packets, each answer within 0.5 s. All boards of the command test bench on the PC. No test with the real app.
- **Code:** `src/app_registers.h` (keys), `src/commands/cmd_getset.cpp` (command), tests `test/test_app_registers` and `test/cmd_golden`.
- **Counterpart:** the phone app uses these names.

## The request

```
--getset <topic>
```

- The packets go only to the app that asked, over Bluetooth or LAN. The packets sent at connect are unchanged.
- Topics are lower case, one per command. The command answers with text `getset: no topic <xy> on this board` when the topic is unknown,
  missing, or not available on this board.
- Older firmware answers `--wrong command --getset ...`. Take that as "not supported".
- On the USB or net console the same JSON appears as a text line.
- Setting stays with the commands that exist. Ask again after saving: a node can refuse or limit a value, and some refusals are
  written to the console only.

## Rules for all `--getset` packets

- At most 244 bytes. The sizes below are worst cases.
- **A key is missing when the board does not have the feature.** Hide the control then. Do not rely on the order of the keys.
- Switches are `true` or `false`, numbers are numbers.
- No password is ever sent, only whether one is set.
- Only `TL1` can pass 244 bytes, with about 40 or more quotes or backslashes in its lists. `VALUES` is then missing, and the node logs `app.drop why=reg_cut`.
- Half a character at the end of a text, left by a set command that cuts by bytes, is not sent.

## Topics

| Topic      | `TYP`        | Content                           | Worst size | Boards                                         |
| ---------- | ------------ | --------------------------------- | ---------- | ---------------------------------------------- |
| `sys`      | `SY`         | Network, power, remote management | 146        | all                                            |
| `tel`      | `TL1`, `TL2` | Telemetry                         | 204, 133   | all                                            |
| `store`    | `ST`, `STL`  | Store node                        | 72, 183    | builds with the store node                     |
| `upd`      | `UP`         | Firmware update                   | 60         | ESP32                                          |
| `beep`     | `BP`         | Beeper                            | 138        | ESP32 without T-Deck and T-Deck Plus, T114     |
| `posframe` | `PF`         | Position frame                    | 156        | all                                            |
| `aprswx`   | `AX1`, `AX2` | Weather to APRS-IS                | 128, 62    | ESP32                                          |
| `block`    | `BC`         | Blocklist of the node             | 182        | all                                            |
| `ionames`  | `INA`, `INB` | Pin names of the port expander    | 163 each   | all                                            |
| `disp`     | `DP`         | Display                           | 69         | boards with an OLED, T-Deck, T-Deck Plus, T114 |

### `sys`

`{"TYP":"SY","WIFI":true,"BLE":true,"NETM":0,"GWPH":false,"RM":true,"RMS":false,"LPWR":false,"LBSLP":false,"GPIOC":false,"DHT":11,"RXAMP":true}`

| Key     | Meaning                   | Boards                      | Set with                     |
| ------- | ------------------------- | --------------------------- | ---------------------------- |
| `WIFI`  | WiFi on                   | ESP32                       | `--wifi on\|off`             |
| `BLE`   | Bluetooth on              | all                         | `--ble on\|off`              |
| `NETM`  | 0 WiFi, 1 Ethernet        | T-ETH Elite, T-Connect Pro  | `--netmode wifi\|eth`        |
| `GWPH`  | gateway over the phone    | all but RAK4631             | `--gwphone on\|off`          |
| `RM`    | remote management (RM1)   | all                         | `--remotemgmt on\|off`       |
| `RMS`   | lock after wrong attempts | all                         | `--rmstrictsecurity on\|off` |
| `LPWR`  | low power                 | boards with this mode       | `--lowpower on\|off`         |
| `LBSLP` | deep sleep on low battery | boards with this protection | `--lowbattsleep on\|off`     |
| `GPIOC` | free pins may be switched | ESP32                       | `--gpiocontrol on\|off`      |
| `DHT`   | sensor type 11 or 22      | boards with a 1-Wire pin    | `--dht 11\|22`               |
| `RXAMP` | receive amplifier         | Heltec V4.3                 | `--rxamp on\|off`            |

- `--wifi off` and `--ble off` are refused when they would close the last way to the node. They then need `--wifi off confirm` or `--ble off confirm`.
- `--gwphone on` needs a Bluetooth code. `--netmode` restarts the node after 5 s.

### `tel`

`{"TYP":"TL1","PTIME":15,"PARM":"temp,hum","UNIT":"C,%","VALUES":"temp,hum"}`
`{"TYP":"TL2","FORMAT":"none","EQNS":"none"}`

- Replaces `TM`, which holds everything in one packet and loses its end when the lists are long. `TM` and `--tel` stay for older apps; there the key is `VALES`.
- Set with `--parm`, `--unit`, `--values`, `--ptime`, `--format`, `--eqns`. `none` clears a list.
- `PTIME` in minutes, 5 to 120. `PARM` and `UNIT` hold up to 13 items, `VALUES` up to 5.

### `store`

`{"TYP":"ST","MODE":"list","HOLD":24,"SLOTS":50,"USED":3,"NOTE":true}`
`{"TYP":"STL","CALLS":"OE1KBC-4,DK5EN-14"}`

- `MODE`: `off`, `own`, `list`, `heard`, set with `--store <mode>`. `HOLD`: 1 to 168 hours (`--storetime`). `SLOTS`: 1 to 50 (`--storeslots`).
- `USED`: messages held now, read only. `NOTE`: tell the sender (`--storenotice on|off`).
- `CALLS`: up to 16 (`--storecall <list>`, empty it with `none`). A wrong list is refused on the console only.
- Texts and senders of stored messages stay on the node.

### `upd`

`{"TYP":"UP","MODE":1,"CHAN":0,"DAY":0,"DELAY":3,"TIME":180}`

| Key     | Value read                                    | Set with                             |
| ------- | --------------------------------------------- | ------------------------------------ |
| `MODE`  | 1 notify, 2 automatic                         | `--autoupdate notify`                |
| `CHAN`  | 0 prod, 1 dev                                 | `--updchan prod\|dev`                |
| `DAY`   | 0 no planned install, 1 to 7 Monday to Sunday | `--autoupdate day off\|mon` to `sun` |
| `DELAY` | 0 to 7 days after the release                 | `--autoupdate delay 0` to `7`        |
| `TIME`  | minutes since midnight                        | `--autoupdate time HH:MM`            |

- Do not offer the automatic mode: `--autoupdate auto` is locked. `--updchan dev` works only in builds with the dev channel.

### `beep`

`{"TYP":"BP","ON":true,"ALARM":false,"TIME":60,"EMGRP":0,"DM":true,"GRP":true,"MDM":0,"MGRP":0,"MALM":0,"PIN":0,"LED":0,"POL":0}`

- `ON`: `--beep on|off`. `ALARM`: `--beep alarm on|off`. `TIME`: 10 to 3600 s (`--beep time`). `EMGRP`: emergency group 0 to 99999 (`--beep emgrp`).
- `DM` and `GRP`: `true` = beeps, set with `--beep dm on|off` and `--beep group on|off`.
- `MDM`, `MGRP`, `MALM`: melody 0 to 3, `--beep melody dm|group|alarm <n>`. While the alarm is on, a direct message uses the alarm melody.
- `PIN`, `LED` (0 = none), `POL` (0 active high, 1 active low): ESP32 only, `--beep pin`, `--beep led`, `--beep pol high|low`.

### `posframe`

`{"TYP":"PF","VALS":"press,hum,temp","PTIME":0,"TSWAP":false,"KEEP":false,"UVTAG":false}`

- `VALS`: the words of `--posvalues`. `off` = the classic frame, `none` = no optional value.
- `PTIME`: 0 = default, otherwise 300 to 86400 s (`--postime`).
- `TSWAP`: `--tempswap on|off`. `KEEP`: `--posparmkeep on|off`.
- `UVTAG`: `--uvtag on|off`, only in builds with the UV sensor. While `VALS` holds a list, that list decides, not `UVTAG`.

### `aprswx`

`{"TYP":"AX1","ON":false,"INT":10,"CALL":"","SRV":"euro.aprs2.net","PORT":14580,"PASS":false}`
`{"TYP":"AX2","FLD":"wind,gust,t:main,hum,b:qnh"}`

- `PASS`: whether a passcode is stored. A stored passcode can be replaced, not cleared.
- Set with `--aprswx on|off`, `--aprswxint` (5 to 1440 min), `--aprswxcall` (`-` clears it), `--aprsis server|port|pass`, `--aprswxfields`.
- `--aprswx on` is refused without passcode, WiFi name or call sign. That refusal does not reach the app: ask again and compare `ON`.

### `block`

`{"TYP":"BC","CALLS":"DL1ABC,DL2XYZ-12"}`

- Up to 16 call signs. Set with `--blockcall <list>`, empty it with `--blockcall none`. A wrong list is refused on the console only.

### `ionames`

`{"TYP":"INA","N":["Relay 1","","","","","","",""]}` for A0 to A7, `INB` for B0 to B7.

- Direction and state come in `IO` (`--io`). Up to 15 bytes per name, set with `--setio <pin> in|out <name>`.
- Always eight names. When many quotes make the packet too long, all names are cut to the same length.
- One name alone cannot be cleared. `--setio clear` clears all names and sets all pins to input.

### `disp`

`{"TYP":"DP","THEME":0,"FONT":0,"BRIGHT":16,"BRNIGHT":4,"BLMODE":0}` on a T-Deck, `{"TYP":"DP","CONTR":255}` on a board with an OLED.

| Key       | Value read                   | Boards                    | Set with                     |
| --------- | ---------------------------- | ------------------------- | ---------------------------- |
| `THEME`   | 0 auto, 1 dark, 2 light      | T-Deck, T-Deck Plus, T114 | `--theme auto\|dark\|light`  |
| `FONT`    | 0 small, 1 medium, 2 large   | T-Deck, T-Deck Plus       | `--chatfont s\|m\|l`         |
| `BRIGHT`  | brightness by day, 1 to 16   | T-Deck, T-Deck Plus       | `--bl day <n>`               |
| `BRNIGHT` | brightness by night, 1 to 16 | T-Deck, T-Deck Plus       | `--bl night <n>`             |
| `BLMODE`  | 0 day, 1 auto, 2 night       | T-Deck, T-Deck Plus       | `--bl mode day\|auto\|night` |
| `CONTR`   | 1 to 255                     | boards with an OLED       | `--contrast <n>`             |

The T114 has no light sensor and reports only 1 or 2.

## Transmit power: not every number is allowed

`TXP` in `SN` and `--txpower` are unchanged, but the list the app offers should be right. T-Beam, T-LoRa V2.1 and RA-01 boards (SX127x radio) take 2 to 17 and
20 dBm. The node refuses 18 and 19 with a text. Most other boards take 1 to 22 dBm.

## Other registers the app reads

These come with the packets sent at connect, after a setting command, or with `--wx` and `--seset`. All keys below
are optional for the app, older firmware does not send them.

| Register     | Key     | Meaning                                                                                                             |
| ------------ | ------- | ------------------------------------------------------------------------------------------------------------------- |
| `SN1`, `SN2` | `BLEDS` | Board LED mode while `BLED` is `true`: `true` steady, `false` flash. Missing: mode unknown.                         |
| `S1`         | `WINDC` | Anemometer calibration in km/h per Hz, `--windcal <x>`, 0.1 to 100. ESP32 only.                                     |
| `W`          | `UVI`   | UV index, mean since the last telemetry frame, one decimal. Missing: sensor off or no value yet.                    |
| `W`          | `WSPD`  | Wind speed in km/h, mean since the last telemetry frame. Missing: anemometer off or no value yet, never show 0.     |
| `W`          | `WGST`  | Gust in km/h, highest 3 s mean since the last telemetry frame. Needs 3 samples, so it can appear later than `WSPD`. |

- **`SN2`** is sent right after `SN1`. It holds `GWS`, `BLED`, `CHGLED`, `BLEDS`, `LEDNF`, `NCON`, `KISS`, `BEEP` and
  `POSPRE`, as far as the board has them. The keys that were in `SN` or `SN1` before stay there too until the app reads
  `SN2`.
- **`SN1` can drop `BLEDS` and `LEDNF`** when the via call sign, the web password and the time zone are all close to
  their maximum length. `SN2` has room for both.
- **`W`: the fixed keys are always there and never `null`:** `TEMP`, `TOFFI`, `TOUT`, `TOFFO`, `HUM`, `PRES`, `QNH`,
  `ALT`, `GAS`, `CO2`, `VBUS`, `VSHUNT`, `VAMP`, `VPOW`. Unknown is `0`. Without one of them the Info page of the app
  stays empty (`src/ble_wx_json.h`).
- `W` also arrives unasked. A refused `--windcal` or `--board led` gets no packet: ask again with `--seset` or
  `--nodeset`.

Also older than the topics above:

| Packet | Command       | Content                          |
| ------ | ------------- | -------------------------------- |
| `TM`   | `--tel`       | Telemetry, can be cut            |
| `AN`   | `--analogset` | Analog input, not on RAK4631     |
| `IO`   | `--io`        | Port expander, without names     |
| `S1`   | `--seset`     | Key `226TX`, INA226 in the frame |

## Reconnecting over Bluetooth

For the app, after a lost link:

- Retry with growing waits from 2 to 30 s. Use `autoConnect` on Android.
- After the phone vanished silently the node cannot be connected for up to 4 s (ESP32) or 2 s (nRF52), until the
  link times out on its side.
- A first attempt that fails with error `0x3E` is normal. Try again.

## Not in any register yet

- Whether relay hold-back on noise (`--relaynoise`) is on.
- Whether a node password or a WiFi password is set.
- Whether `--applinkdebug` is on.

## Not built: live data

Pins (`/pinstatus`, `/pinassign`, `/gpiostatus`), update progress (`/austatus`), contents of the store node,
neighbours, path, receive log and spectrum are views, not settings. They are larger than one packet and need one
common way to send long answers in parts.

## Not checked

- The real app, and Bluetooth on a T-Deck, RAK4631 or T114.
- Which of these settings exist in the official firmware.
