# App handoff: board LED mode, anemometer calibration, UV/wind values over BLE

Brief for an AI agent working on the MeshCom phone app. The firmware side is done on the fork
(`fork-dev`); this document lists what the app has to read and show. Firmware reference:
`src/command_functions.cpp` (SN, S1 and W registers).

## Goal

1. The board LED setting shows three states: off, flash, steady. Today the app can only tell on
   from off.
2. The anemometer calibration (`--windcal`) is shown and editable in the app, with the stored
   value read back from the node.
3. The app shows the measured UV index, wind speed and gust.

## Transport, as it is today

- The app sends console commands as text over BLE (`--...`). The node answers with JSON
  registers, each one BLE frame, each at most 244 bytes of JSON. Every register has a `TYP` key.
- A setting command answers with the register that holds the setting:
  - `--board led on|steady|off` answers with `SN` (and `SN1`).
  - `--windcal <x>`, `--wind on|off`, `--uv on|off` answer with `SE` and `S1` when accepted.
- Measured weather values come in the `W` register. `--wx` asks for it, and the node also sends
  `W` on its own (after a position from the phone and with its periodic weather update).
  The parser must accept a `W` frame the app did not ask for. While the weather view is open the
  app may poll `--wx` (suggested: every 10 to 30 s, not faster).

## New keys

All new keys are additive. No existing key was renamed, retyped or moved.

| Register | Key     | Type   | Meaning                                                                                                              |
| -------- | ------- | ------ | -------------------------------------------------------------------------------------------------------------------- |
| `SN1`    | `BLEDS` | bool   | Board LED mode when `BLED` (in `SN`) is true: `true` = steady, `false` = flash. Absent when no board LED (see note). |
| `S1`     | `WINDC` | number | Anemometer calibration in km/h per Hz (range 0.1 to 100). ESP32 boards only.                                         |
| `W`      | `UVI`   | number | UV index, mean since the last telemetry frame, one decimal. Only when the UV sensor is on and has a value.           |
| `W`      | `WSPD`  | number | Wind speed in km/h, mean since the last telemetry frame, one decimal. Only when the anemometer is on.                |
| `W`      | `WGST`  | number | Gust in km/h: highest 3 s mean since the last telemetry frame, one decimal. Needs 3 samples, so it can lag `WSPD`.   |

Existing keys the app already reads and that belong to these features:

| Register | Key     | Type | Meaning                                                                        |
| -------- | ------- | ---- | ------------------------------------------------------------------------------ |
| `SN`     | `BLED`  | bool | Board LED on (flash or steady) or off. Absent when the board has no board LED. |
| `SN1`    | `LEDNF` | text | Comma list of LEDs this board does not have (`BLED`, `CHGLED`).                |
| `S1`     | `WIND`  | bool | Anemometer switched on (`--wind on`). ESP32 only.                              |
| `S1`     | `WINDP` | int  | Anemometer GPIO (`--windpin`), 0 = not set. ESP32 only.                        |
| `S1`     | `UV`    | bool | UV sensor switched on (`--uv on`). ESP32 only.                                 |
| `S1`     | `UVF`   | bool | UV sensor (LTR390) found on the I2C bus.                                       |

Note on `BLEDS`: in one extreme case the node leaves it out to stay within the 244-byte frame:
when the via call sign, the web password and the time zone string are all at or near their
maximum length (39, 19 and 39 characters). Treat a missing `BLEDS` like older firmware (mode
unknown). `BLEDS` is the stored setting; while remote maintenance switches the LED itself, the
physical LED can differ from it.

Note: `WIND` in `S1` is the on/off switch, `WSPD` in `W` is the measured speed. Do not mix them.

## What the app has to do

### Board LED

- Show a three-way choice: off, flash, steady.
- Derive the state from `SN` (`BLED`) and `SN1` (`BLEDS`): `BLED` false = off; `BLED` true and `BLEDS` true = steady;
  `BLED` true and `BLEDS` false = flash.
- `BLED` true and `BLEDS` absent: older firmware. Show "on" (flash or steady unknown) and do not
  guess.
- `BLED` absent (or listed in `LEDNF`): the board has no board LED; hide the control.
- Commands: off = `--board led off`, flash = `--board led on`, steady = `--board led steady`.
  After sending, update the control from the `SN`/`SN1` answer, not from what was sent. When the
  node refuses (the LED pin is taken by a OneWire/DHT sensor), it sends no answer at all: if no
  `SN` arrives within a few seconds, send `--nodeset` and show the state from that answer.

### Anemometer calibration

- Show `WINDC` as a number field (km/h per Hz, 0.1 to 100, two decimals are enough).
- Send `--windcal <x>` with a dot as decimal separator (for example `--windcal 2.4`). On success
  the node answers with `S1`; show `WINDC` from it. A value out of range (or not a number) is
  ignored and gets no answer at all: if no `S1` arrives within a few seconds, send `--seset` and
  show `WINDC` from that answer.
- `WINDC` absent: older firmware or an nRF52 board. Hide the field or show it read-only as
  unknown.
- Some ESP32 boards have no anemometer support in their build (T-Deck Pro, T5 e-paper, Vision
  Master, Wireless Paper). They still send `WIND`, `WINDP` and `WINDC`, but `--windcal` and
  `--wind on` are answered with "not supported" on the console only, with no `S1`, and change
  nothing. Use the same `--seset` fallback.

### UV and wind values

- Show `UVI`, `WSPD` (km/h) and `WGST` (km/h) in the weather view next to temperature, humidity
  and pressure.
- A missing key means "no value": sensor off, no sample yet, or older firmware. Show a dash,
  never 0.
- `WSPD` and `UVI` are means over the current telemetry window, `WGST` its highest 3 s mean. Right after the node sends its
  telemetry the window starts again, so a value can briefly be absent.

## Compatibility

- Older firmware sends none of the new keys. Every new key must be optional in the parser.
- nRF52 boards (RAK4631 and others) never send `WINDC`, `UVI`, `WSPD`, `WGST`, `WIND`, `WINDP`,
  `UV`, `UVF`.

## Testing in the app

- Board with board LED (for example Heltec V3): switch off, flash, steady; after each step the
  control matches the `SN`/`SN1` answer; after a node reboot the state is still the same.
- ESP32 board: `--windcal 2.4`, then `--windcal 3.1`; the field shows the value from `S1`.
- With `--wind on` and a pin set (`--windpin <gpio>`) but no anemometer connected: `WSPD`
  shows 0.0 after about 2 s, `WGST` after about 4 s. With `--wind off`: dashes.
- Older firmware: the LED control shows on/off only, no calibration value, no wind values; no
  crash, no wrong values.
