# T-Beam 1W: PA calibration and low-voltage cut-off (implementation brief)

Date: 2026-12-02. For a coding agent in `MeshCom-Firmware-DEV-Main` (branch `fork-dev`, read at `dd856b3a`).
Source: conducted measurements by Hans DD7MH on his T-Beam 1W `DD7MH-66` (2026-11-30 and 2026-12-02),
analysis by DK5EN. Proposed backlog ids: `TBEAM1W-PWR-02` (power cap and UI) and `TBEAM1W-UVLO-01`
(low-voltage cut-off). Follow-up to `TBEAM1W-PWR-01` (#1301, `docs/plan-tbeam1w-txpower-20261121.md`),
which made boot and runtime use the SX1262 datasheet PA mode; all data below was taken with that fix in place.

Raw data (Hans' sheets, kept as provenance) in
[`measurements/tbeam1w-dd7mh-66-20261202/`](measurements/tbeam1w-dd7mh-66-20261202/): USB 5.1 V and 8 V battery
(2026-11-30, table and chart), USB 5.1 V and 7.2 V bench supply (2026-12-02, table and chart).

## 1. Decisions (operator, 2026-12-02)

| Topic                 | Decision                                                                                                                                                                                                            |
| --------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Power limiting        | Cap at TX time. The user's stored `node_power` stays untouched; the radio gets `min(node_power, cap(supply))`. The cap follows the supply voltage at runtime and is logged when it bites.                           |
| Meaning of "TX Power" | Unchanged: the setting is the SX1262 chip power in dBm, on every board, for `--txpower`, `/setparam/?txpower=` and remote control. The T-Beam 1W additionally shows the effective setting and the estimated output. |
| Low-voltage cut-off   | Yes, as its own work package in this brief (section 6), own commit.                                                                                                                                                 |
| Cap values            | 2026-12-02 evening: 16 / 18 / 19 as in section 4.3 confirmed (not "maximum without fold-back").                                                                                                                     |
| No fold-back          | The effective output must never drop when the user raises the setting, on any supply (section 5.2 point 7).                                                                                                         |
| Shipping              | Both work packages ship in the fork release `v4.40a.12.03` so Hans can re-measure on it. Not in the upstream PR `pr/libs-safeboot-dns-wire`; that branch stays untouched.                                           |
| Data basis            | Implement now with the values of one unit. Hans then re-measures with both units (`DD7MH-66`, `DD7MH-77`) on the new firmware and reports back (section 7). Constants may move after that; keep them in one place.  |

## 2. Measurement setup

- Analyzer Aaronia V6ECO 150XA-6, power measurement, 10 dB attenuator, conducted. QRG 438.175 MHz. Harmonics
  (866.35 MHz, 1299.525 MHz) were not measured. TX triggered by "send position".
- Series A (2026-11-30): USB 5.1 V, and Sony NP-F550 2S battery at about 7.9 to 8.0 V.
- Series B (2026-12-02): bench power supply 7.2 V on the battery pins (no battery). The USB column of series B is
  identical to series A (comparison column), so it is shown once below.
- DC current: read off the supply, error about ±5 mA, includes the receive share (about 300 mA on USB, about
  250 mA at 7.2 V per the sheet headers). The 8 V battery series has no current column.
- "Setting" is the web server TX power, i.e. the dBm value handed to the SX1262 (`getPower()` -> `rfApplyOutputPower`).

## 3. Measured data (DD7MH-66)

| Setting (dBm) | 5.1 V USB out (dBm) | (mW) | DC (mA) | 7.2 V PSU out (dBm) | (mW) | DC (mA) | 8 V battery out (dBm) | (mW) |
| ------------- | ------------------- | ---- | ------- | ------------------- | ---- | ------- | --------------------- | ---- |
| -9            | 4.80                | 3.0  | 925     | 4.90                | 3.1  | 885     | 4.80                  | 3.0  |
| -8            | 6.00                | 4.0  | 925     | 6.20                | 4.2  | 886     | 6.00                  | 4.0  |
| -7            | 7.00                | 5.0  | 925     | 7.20                | 5.2  | 890     | 7.00                  | 5.0  |
| -6            | 8.00                | 6.3  | 930     | 8.20                | 6.6  | 888     | 8.00                  | 6.3  |
| -5            | 10.20               | 10.5 | 926     | 9.90                | 9.8  | 888     | 10.30                 | 10.7 |
| -4            | 10.50               | 11.2 | 930     | 10.60               | 11.5 | 890     | 10.50                 | 11.2 |
| -3            | 11.20               | 13.2 | 935     | 11.30               | 13.5 | 899     | 11.10                 | 12.9 |
| -2            | 12.40               | 17.4 | 932     | 12.50               | 17.8 | 893     | 12.30                 | 17.0 |
| -1            | 13.40               | 21.9 | 960     | 13.30               | 21.4 | 895     | 13.30                 | 21.4 |
| 0             | 14.40               | 27.5 | 961     | 14.50               | 28.2 | 896     | 14.30                 | 26.9 |
| 1             | 15.20               | 33.1 | 940     | 15.40               | 34.7 | 894     | 15.20                 | 33.1 |
| 2             | 16.30               | 42.7 | 954     | 16.40               | 43.7 | 897     | 16.30                 | 42.7 |
| 3             | 17.00               | 50.1 | 948     | 17.15               | 51.9 | 901     | 17.00                 | 50.1 |
| 4             | 18.40               | 69.2 | 950     | 18.45               | 70.0 | 900     | 18.30                 | 67.6 |
| 5             | 19.00               | 79.4 | 950     | 19.25               | 84.1 | 901     | 19.10                 | 81.3 |
| 6             | 20.20               | 105  | 962     | 20.35               | 108  | 907     | 20.20                 | 105  |
| 7             | 21.35               | 136  | 960     | 21.40               | 138  | 914     | 21.30                 | 135  |
| 8             | 22.30               | 170  | 960     | 22.45               | 176  | 917     | 22.30                 | 170  |
| 9             | 23.30               | 214  | 960     | 23.50               | 224  | 923     | 23.40                 | 219  |
| 10            | 24.20               | 263  | 978     | 24.40               | 275  | 932     | 24.20                 | 263  |
| 11            | 25.00               | 316  | 980     | 25.30               | 339  | 940     | 25.10                 | 324  |
| 12            | 25.90               | 389  | 1010    | 26.20               | 417  | 957     | 26.10                 | 407  |
| 13            | 26.75               | 473  | 1028    | 27.15               | 519  | 967     | 27.10                 | 513  |
| 14            | 27.50               | 562  | 1050    | 28.05               | 638  | 987     | 28.00                 | 631  |
| 15            | 28.30               | 676  | 1080    | 28.95               | 785  | 1023    | 29.00                 | 794  |
| 16            | 29.10               | 813  | 1135    | 29.95               | 989  | 1070    | 30.00                 | 1000 |
| 17            | 29.70               | 933  | 1187    | 30.75               | 1189 | 1125    | 30.90                 | 1230 |
| 18            | 30.20               | 1047 | 1233    | 31.50               | 1413 | 1201    | 31.70                 | 1479 |
| 19            | 30.30               | 1072 | 1273    | 32.10               | 1622 | 1261    | 32.30                 | 1698 |
| 20            | 30.50               | 1122 | 1290    | 32.50               | 1778 | 1331    | 32.50                 | 1778 |
| 21            | 30.70               | 1175 | 1295    | 32.75               | 1884 | 1370    | 33.20                 | 2089 |
| 22            | 30.70               | 1175 | 1292    | 32.55               | 1799 | 1325    | 33.00                 | 1995 |

## 4. Evaluation

### 4.1 Gain and compression

Linear gain from setting to output is **14.3 dB** on all three supplies (median of out minus setting over settings
-2 to 8). Below, compression = setting + 14.3 dB - measured output; step = change in output for +1 dB setting
(1.00 = linear).

| Setting (dBm) | USB: compression (dB) | USB: step (dB) | 7.2 V: compression | 7.2 V: step | 8 V: compression | 8 V: step |
| ------------- | --------------------- | -------------- | ------------------ | ----------- | ---------------- | --------- |
| 8             | 0.00                  | +0.95          | -0.15              | +1.05       | 0.00             | +1.00     |
| 9             | 0.00                  | +1.00          | -0.20              | +1.05       | -0.10            | +1.10     |
| 10            | 0.10                  | +0.90          | -0.10              | +0.90       | 0.10             | +0.80     |
| 11            | 0.30                  | +0.80          | 0.00               | +0.90       | 0.20             | +0.90     |
| 12            | 0.40                  | +0.90          | 0.10               | +0.90       | 0.20             | +1.00     |
| 13            | 0.55                  | +0.85          | 0.15               | +0.95       | 0.20             | +1.00     |
| 14            | 0.80                  | +0.75          | 0.25               | +0.90       | 0.30             | +0.90     |
| 15            | 1.00                  | +0.80          | 0.35               | +0.90       | 0.30             | +1.00     |
| 16            | 1.20                  | +0.80          | 0.35               | +1.00       | 0.30             | +1.00     |
| 17            | 1.60                  | +0.60          | 0.55               | +0.80       | 0.40             | +0.90     |
| 18            | 2.10                  | +0.50          | 0.80               | +0.75       | 0.60             | +0.80     |
| 19            | 3.00                  | +0.10          | 1.20               | +0.60       | 1.00             | +0.60     |
| 20            | 3.80                  | +0.20          | 1.80               | +0.40       | 1.80             | +0.20     |
| 21            | 4.60                  | +0.20          | 2.55               | +0.25       | 2.10             | +0.70     |
| 22            | 5.60                  | +0.00          | 3.75               | -0.20       | 3.30             | -0.20     |

| Supply        | P1dB at setting | Output at P1dB    | P3dB at setting | Fold-back (output drops with more setting) |
| ------------- | --------------- | ----------------- | --------------- | ------------------------------------------ |
| USB 5.1 V     | 15              | 28.3 dBm (0.68 W) | about 19        | none, flat from 21                         |
| PSU 7.2 V     | about 18        | 31.5 dBm (1.4 W)  | about 21        | 21 -> 22: -0.20 dB                         |
| Battery 8.0 V | 19              | 32.3 dBm (1.7 W)  | about 22        | 21 -> 22: -0.20 dB                         |

### 4.2 Conclusions

- LoRa is a constant-envelope (chirp) modulation, so linearity in the SSB sense is not required. The sensible
  operating point is slightly into compression (about 1 to 1.5 dB), where efficiency is good and the output filter
  handles the harmonics. P3dB is already near saturation and only adds harmonics and current.
- Settings above the cap buy almost nothing: on battery 19 -> 20 gives +0.2 dB for +0.8 dB more compression;
  on USB 17 -> 22 gives +1.0 dB in total for +4 dB compression.
- The fold-back at setting 22 on 7.2 V and 8 V reproduced in several runs (Hans). Possible causes: supply sag,
  driver compression, or the SX1262 over-current protection (`CURRENT_LIMIT 140` in
  `variants/LilyGo_T-Beam-1W/configuration.h:121`, applied at `src/esp32/esp32_main.cpp:1228`). With the cap below
  it no longer matters; not in scope to fix.
- "Lower supply is more linear" (Hans' hypothesis from series B) is not supported: 7.2 V and 8.0 V are identical
  within 0.2 dB up to setting 17; above, 7.2 V compresses earlier (setting 19: 1.20 dB at 7.2 V vs 1.00 dB at 8 V).
  Lower supply means earlier saturation, which looks "flatter" at the top.
- Low end: the steps -9..-4 are irregular (-6 -> -5: +2.2 dB, -5 -> -4: +0.3 dB). This is SX1262 small-power
  behaviour; leave it alone.
- The 8 V series has an outlier at setting 21 (33.20 dBm, step +0.70 after +0.20). Treat it as measurement scatter.

### 4.3 Cap table (criterion: compression at most about 1.5 dB)

| Supply band (filtered battery voltage)          | Max effective setting | Expected output                                     | Basis                                                                 |
| ----------------------------------------------- | --------------------- | --------------------------------------------------- | --------------------------------------------------------------------- |
| No battery reading (USB only, reported as 0 mV) | 16                    | 29.1 dBm (0.81 W), 1.2 dB comp                      | measured, USB series                                                  |
| Battery below 7.2 V                             | 18                    | about 31 dBm (1.3 W)                                | **interpolated**, no data between 5.1 V and 7.2 V; verify (section 7) |
| Battery 7.2 V and above                         | 19                    | 32.1 to 32.3 dBm (1.6 to 1.7 W), 1.0 to 1.3 dB comp | measured, 7.2 V and 8 V series                                        |

- Hysteresis 100 mV between bands, so a voltage that sags under TX load does not toggle the band every sample.
- This supersedes the first proposal in the chat (USB 16 / 6 to 7.5 V 19 / above 7.5 V 20): by the 1.5 dB
  criterion setting 20 is not worth it on any supply, and the low battery band needs one step more headroom.
- Settings at or below the cap are passed through unchanged (no correction of the low end).

## 5. Work package TBEAM1W-PWR-02: power cap and UI

Board guard: `BOARD_TBEAM_1W` only. No other board may change behaviour; nRF52 and other ESP32 boards keep
`getPower()` as is.

### 5.1 Code facts at `dd856b3a`

| What                 | Where                                                       | Note                                                                                                                                                                               |
| -------------------- | ----------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| User setting         | `meshcom_settings.node_power`                               | clamped by `getPower()` (`src/lora_setchip.cpp:167`) to `TX_POWER_MIN`/`TX_POWER_MAX` (-9/22, `src/configuration_default.h:110,114`)                                               |
| Boot PA setup        | `src/esp32/esp32_main.cpp:2463-2480`                        | **writes the clamped value back into `node_power` (`:2476`)**. The voltage cap must not run through this write-back, or a cold boot on USB would persist 16 as the user's setting. |
| Runtime PA setup     | `src/lora_setchip.cpp:579-585`                              | `tx_power = getPower()` then `rfApplyOutputPower(radio, tx_power)` (`src/rf_pa.h`)                                                                                                 |
| Battery voltage      | `battFilteredMv()` (EMA), `battSettled()`, `battReportedMv` | `src/batt_functions.cpp:133-137`: on T-Beam 1W anything below 5000 mV is reported as 0 = USB (the board cannot measure USB voltage)                                                |
| Battery present      | `battDetected()` (`src/batt_pipeline.h:402`)                | use it together with `battSettled()`; before settling treat as the lowest battery band, never as "no limit"                                                                        |
| `--info` output      | `src/command_functions.cpp:7730`, `:8622`                   | prints `getPower()`                                                                                                                                                                |
| Web setup input      | `src/web_functions/web_functions.cpp:3022`                  | number input `txpower`, range `TX_POWER_MIN..TX_POWER_MAX`; keep the range                                                                                                         |
| Remote control range | `src/rm_runtime.cpp:220,249,647`                            | uses `TX_POWER_MAX`; unchanged (the cap is a runtime limit, not a new range)                                                                                                       |

### 5.2 Required behaviour

1. Pure, host-testable function, e.g. `int8_t tbeam1wPowerCap(float filteredMv, bool battPresent, bool settled, int8_t prevCap)`
   in a header-only file (pattern of `src/rf_pa.h`), returning 16 / 18 / 19 with the 100 mV hysteresis. All
   thresholds and caps as named constants in that one file. When the battery is not present or the voltage
   reads 0: USB band (16). When present but not settled: 18.
2. Effective power = `min(getPower(), cap)`. Apply it at both PA call sites (boot and runtime) through one helper,
   so they cannot drift (same rationale as TBEAM1W-PWR-01). `node_power` is never modified by the cap.
3. Re-apply when the band changes at runtime (the battery sample path is the natural trigger). Never reconfigure
   the radio while a TX is in progress; find the existing busy/TX flag and defer. A band change re-applies only
   the output power, not the whole `lora_setchip_new()`.
4. Log once per band change: `[LoRa]...TX power capped: set <n> dBm -> <m> dBm (supply <V> V)`.
5. `--info` and the web info/status page on T-Beam 1W show: setting, effective setting, estimated output in dBm
   and mW (lookup from the table in section 5.3 for the active band), e.g.
   `TX power 20 dBm (effective 19, about 32 dBm / 1.6 W)`.
6. Web setup: below the `txpower` input a hint line on T-Beam 1W only: chip power, about +14 dB at the antenna
   port, current cap. No change to the input range or the stored value.
7. **No fold-back:** for every band, the expected output over the settings -9..22 after the cap is non-decreasing.
   The measured fold-back sits at 21 -> 22 (8 V: 33.2 -> 33.0 dBm, 7.2 V: 32.75 -> 32.55 dBm, with the current
   falling from 1370 to 1325 mA); every cap at or below 21 removes it, and the caps 16/18/19 are well below.

### 5.3 Estimated output for the UI (dBm x 10, index = setting + 9, settings -9..22)

Measured values of DD7MH-66. Use the USB row for the USB band and the 7.2 V row for both battery bands
(conservative). Replace after the re-measurement with the lower of the two units per setting.

```c
// T-Beam 1W, DD7MH-66, 2026-11-30 / 2026-12-02, conducted, 438.175 MHz
static const int16_t TBEAM1W_OUT_DBMx10_USB[32] = {
    48, 60, 70, 80, 102, 105, 112, 124, 134, 144, 152, 163, 170, 184, 190, 202,
    214, 223, 233, 242, 250, 259, 268, 275, 283, 291, 297, 302, 303, 305, 307, 307 };
static const int16_t TBEAM1W_OUT_DBMx10_BAT[32] = {
    49, 62, 72, 82, 99, 106, 113, 125, 133, 145, 154, 164, 172, 184, 192, 204,
    214, 224, 235, 244, 253, 262, 272, 280, 290, 300, 308, 315, 321, 325, 328, 326 };
```

### 5.4 Tests

- Native Unity suite (own env like `native_rf_pa` in `platformio.ini`, `test_build_src = no`): band selection
  incl. hysteresis both directions, USB/0 mV, not-present, not-settled, `min()` with settings below and above the
  cap, the lookup at both ends of the table, and the fold-back guard: for each band the looked-up output of
  `min(setting, cap)` is non-decreasing over -9..22, and every cap constant is below the first setting whose
  measured output falls (22).
- Source pin (technique of `test_rf_pa`): both PA call sites go through the capped helper; the boot write-back at
  `esp32_main.cpp:2476` stores the uncapped value.
- Register the suite in `docs/test-suite-map.md` and run `python3 tools/suite_map.py --write`.
- Build gate: `LilyGo_T-Beam-1W` plus one other SX1262 env and one SX127x env (one `pio` process at a time), to
  prove the guard keeps every other board byte-for-byte in behaviour.
- Bench: repo rule, at most 2 dBm radiated. The cap itself cannot be seen at 2 dBm; check the log line and
  `--info` by setting 22 on USB (cap 16 must be reported) with a dummy load or attenuator on the antenna port and
  the operator's explicit OK, otherwise leave the RF check to Hans (section 7).

## 6. Work package TBEAM1W-UVLO-01: low-voltage cut-off

### 6.1 Report (Hans, 2026-12-02)

PSU on the battery pins, `--maxv` set to 8.4 V (full 2S). Displayed 0 % at 6.62 V, 3 % at 6.80 V. Below that the
cells are deep-discharged, and the node keeps running and damages the pack. Request: shut down at 6.9 V at the latest.

### 6.2 History: upstream issue #1053

- Report (2026-07-11, firmware v4.35p.07.09): T-Beam 1W with a full Sony F550 2S pack logged
  `[ERR]...low Voltage Accu > goto deepsleep` and slept. Workaround: remove the battery, boot on USB, change the
  max voltage from 4.2 V to 8.2 V.
- Root cause: **scaling**, the board defaulted to the single-cell `BAT_MAX_VOLTAGE` of 4.2 V, so a full 2S pack
  was evaluated against the wrong curve. It was not a USB detection problem.
- Upstream fix (oe1kbc, v4.35p.07.11, commit `e0043a56`): "Low battery check is disabled because it's impossible
  to tell if the 1W module is powered by USB." The low-voltage deep sleep was disabled **for every board**. Since
  then no MeshCom node has a deep-discharge guard; #662 ("Low battery standby mode") is de facto open again.
- Earlier fork analysis of the same topic: `docs/archive/issue-962-deepsleep-verdict.md` (option B there is the
  design this work package follows).

### 6.3 Code facts

- A low-voltage deep sleep exists: `battLowVoltageCheck()` in `src/batt_functions.cpp:370-394`, called from the
  sample path at `:447`. It is compiled out for every board (`BATT_LOW_VOLTAGE_DEEPSLEEP` undefined). Its comment
  at `:371` and the one at `:157` describe #1053 as a floating-pin problem; correct them to the scaling cause above.
- Since #1053 the fork added what upstream said was impossible: the BAT-01 presence detector (`battDetected()`,
  `src/batt_pipeline.h:402`) and an EMA-only decision (`battLowVoltage()`, `:153`: settled, battery detected,
  1 V floor). On T-Beam 1W a reading below 5000 mV is reported as 0 mV = USB (`src/batt_functions.cpp:133-137`).
- Its threshold is `BAT_MIN_VOLTAGE`, 6.5 V on T-Beam 1W (`variants/LilyGo_T-Beam-1W/configuration.h:76`), which is
  also the 0 % point of the percentage curve. `BAT_MAX_VOLTAGE` there is 8.1 V while Hans runs `--maxv 8.4`.
- ESP32 deep sleep is entered by `esp32EnterDeepSleep()` (`src/esp32/esp32_sleep.cpp:84`, `esp_deep_sleep_start()`
  at `:286`). The only wake source today is the button (`esp_sleep_enable_ext1_wakeup`, `:265-267`). There is no
  timer wake and no `RTC_DATA_ATTR` state anywhere in `src/`. Wake cause is read at `src/esp32/esp32_main.cpp:1607`.

### 6.4 Required behaviour

1. Enable the check for `BOARD_TBEAM_1W` only (define in the variant, not globally).
2. Own threshold constants in the variant config, e.g. `BAT_CUTOFF_VOLTAGE 6.9` and `BAT_RECOVER_VOLTAGE 7.2`
   (recovery threshold, unloaded). Do not raise `BAT_MIN_VOLTAGE` for this; it drives the percentage display.
3. **Opt-in setting**, persistent (e.g. `--lowbattsleep on|off`, stored in `meshcom_settings`, sanitized like the
   other flags, shown in the web setup). Default **off** in the shared code so upstream can take it without
   re-arguing #1053. Default **on** for `BOARD_TBEAM_1W` (variant define), because that is what the user asked for;
   the agent states this split in the commit and in any upstream PR.
4. **"Seen charged" latch:** the guard arms only after the pack has been measured at or above
   `BAT_RECOVER_VOLTAGE` once in the current uptime. A wrong scale, a half-empty pack at boot, or a cold boot on a
   sagging pack can then never send the node straight to sleep (the #1053 trap). Exception: a wake from the
   guard's own timer (point 6) counts as armed.
5. Decide on the settled, filtered voltage with a debounce (e.g. below threshold for at least 60 s of samples), so
   the sag during a 1.5 W TX burst cannot trigger it. Never trigger when `battDetected()` is false or the reading
   is 0 mV (USB).
6. **Timer-wake recovery loop:** before sleeping, set a flag in RTC memory (`RTC_DATA_ATTR`, reason "low battery")
   and arm a timer wake of about 10 minutes in addition to the button wake. On wake with that flag and timer cause:
   measure the battery unloaded (radio, display, GPS, Wi-Fi and BLE not started, no TX). Above
   `BAT_RECOVER_VOLTAGE`: clear the flag and boot normally, with a one-time "battery low, recovered" log line and
   display notice. Below: go straight back to sleep within a few hundred ms. A button wake always boots normally
   (the user's override), but the guard re-arms by its own rules.
7. Before sleeping: log line, display off (existing code does both).
8. Measure and state in the commit the sleep current of the T-Beam 1W on the 2S pack (ESP32 deep sleep plus
   charger and LDO quiescent current) and the resulting loss per day. The guard slows deep discharge, it does not
   disconnect the pack.
9. Correct the two #1053 comments in `src/batt_functions.cpp` (`:157`, `:371`).
10. Tests: native tests for the decision (below / above / debounce / USB 0 mV / not detected / not settled / latch
    not yet armed / latch armed / setting off) and for the wake decision (flag + timer + low -> sleep again,
    flag + timer + recovered -> boot, button -> boot); source pin that the define is set only in the T-Beam 1W
    variant. Bench (Hans, section 7 run 6, plus a recovery check): supply slowly down to 6.8 V -> sleeps; held at
    7.0 V -> wakes every 10 min and sleeps again; raised to 7.3 V -> boots at the next wake; USB only, no pack ->
    never sleeps.
11. Release note: T-Beam 1W now sleeps below 6.9 V battery and wakes by itself once the pack is recharged above
    7.2 V; other boards can enable it with the setting.

## 7. Re-measurement by Hans (after the firmware is built)

Hans measures both units `DD7MH-66` and `DD7MH-77` with the new firmware, same setup as section 2.

| Run | Supply                                                             | Settings                   | Record                                                                                 |
| --- | ------------------------------------------------------------------ | -------------------------- | -------------------------------------------------------------------------------------- |
| 1   | USB 5.1 V                                                          | -9, 0, 8, 12 to 22 in 1 dB | output dBm, DC current, the cap from the log or `--info`                               |
| 2   | PSU on battery pins 6.6 V                                          | 12 to 22 in 1 dB           | same; this verifies the interpolated low band (cap 18)                                 |
| 3   | PSU 7.0 V and 7.2 V                                                | 12 to 22 in 1 dB           | same; checks the 7.2 V band edge and hysteresis                                        |
| 4   | PSU 8.2 V or full battery                                          | 12 to 22 in 1 dB           | same                                                                                   |
| 5   | Battery plus USB plugged in                                        | 16, 19, 22                 | which band the firmware picks and the output (which rail feeds the PA?)                |
| 6   | PSU slowly down to 6.8 V, then held at 7.0 V, then raised to 7.3 V | idle                       | cut-off time and voltage; at 7.0 V wakes every 10 min and sleeps again; at 7.3 V boots |

Expected: at the cap, output is within about 1.5 dB of linear (setting + 14.3 dB); above the cap the output stays
constant; no fold-back. Then update the constants and the two lookup rows with the lower value of the two units
per setting.

## 8. Open points

- No data between 5.1 V and 7.2 V: the low battery band (18) is interpolated (run 2 settles it).
- Unit-to-unit spread unknown until `DD7MH-77` is measured.
- Harmonics were not measured; the cap is chosen to reduce them, not proven to.
- Which supply feeds the PA when USB and battery are both connected is unknown (run 5).
- Upstream: both work packages are fork-first on `fork-dev`. An upstream PR follows the repo's `/submit-pr` rules
  (German body) once Hans' re-measurement is in.
