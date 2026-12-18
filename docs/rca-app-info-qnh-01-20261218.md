# APP-INFO-QNH-01: MeshCom app shows a blank Info page, the app has to be killed

Date: 2026-12-18. Tree: `fork-dev` at `ba33e98d`, read-only analysis of firmware and app source. Not reproduced on a
phone. Status: fixed on `fork-dev` (`src/ble_wx_json.h`), see section 8.

## 1. Problem

Field report: with the latest firmware, the Info tab of the MeshCom app shows an empty page after connecting to a node.
The only way out is to kill the app. It happens over BLE and over LAN (App Link).

## 2. Root cause

1. `8f3fb28c` (2026-12-13, ALT-QNH wave 6b; upstream as `c52417cb`) made the `QNH` key of the phone register `W`
   conditional, `src/command_functions.cpp:9237`:

   ```cpp
   if(meshcom_settings.node_press_asl != 0.0f)   // 0.0 = QNH unknown (no altitude): key omitted
       wdoc["QNH"] = meshcom_settings.node_press_asl;
   ```

   Before that commit the key was always sent, with `0` for "no value".

2. The app stores the parsed `W` object as it is and renders it in `src/pages/Info.tsx`:

   ```tsx
   {
     wx_s.QNH !== 0 && row("QNH", wx_s.QNH.toFixed(1) + " hPa");
   }
   ```

   Without the key, `undefined !== 0` is true and `undefined.toFixed()` throws a TypeError.

3. The app has no React error boundary, so React 18 unmounts the whole tree including the tab bar.

Both transports carry the same `W` register, hence the same failure over BLE and App Link.

Second effect: `src/hooks/MessageHandler.ts` also calls `wx_data.QNH.toFixed(2)`. If the own position is already in the
app database, its weather values are no longer updated.

## 3. Affected

| What     | Affected                                                                               | Not affected           |
| -------- | -------------------------------------------------------------------------------------- | ---------------------- |
| Nodes    | `node_press_asl == 0`: no pressure sensor, or a pressure sensor without known altitude | nodes with a valid QNH |
| Fork     | v4.41a.12.14, v4.41a.12.17, `fork-dev`                                                 | v4.41a.12.13 and older |
| Upstream | v4.41a.12.18 (current "Latest")                                                        | v4.41a                 |
| App      | 4.30 (source checked), `origin/main` at `08c31a0` (4.31)                               |                        |

## 4. Why the tests did not catch it

`test_qnh_json_omits_unknown` in `test/test_alt_store_pins/test_alt_store_pins.cpp` pins the omission as the wanted
behaviour. Nothing checks the register against what the app reads.

## 5. Requested fix

- Always send `wdoc["QNH"]`, with `0` for unknown. The app hides the row at `0`.
- Replace `test_qnh_json_omits_unknown` with a test that fails on the current code and passes after the fix: the key is
  sent unconditionally.
- Check the other unconditional keys the app calls `.toFixed()` on: `TEMP TOUT HUM PRES QNH ALT GAS CO2` in `W`,
  `VBUS VSHUNT VAMP VPOW` in `W` with INA226, `LAT LON` in `G`. They must never be absent or `null` (a NaN or Inf float
  serialises as `null`).
- Check the size: `W` must still fit `BLE_JSON_PAYLOAD_MAX` (244), because `bleJsonFrameFailSoft()` drops trailing keys.
- Leave the other ALT-QNH rules alone (`/Q=`, `/A=`, `/F=`, APRS-IS `b` stay omitted when unknown).

Acceptance: a node without a pressure sensor answers `--wx` over BLE with `"QNH":0`, and the Info tab of the app opens.

## 6. Follow-up, not part of this fix

- Upstream PR to icssw-org, since v4.41a.12.18 carries the bug.
- App PR: tolerate missing keys and add an error boundary.

## 7. Workaround

Do not open the Info tab, or go back to upstream v4.41a. On a node with a pressure sensor, setting the altitude is
enough.

## 8. Fix

- `bleWxFixedKeys()` in `src/ble_wx_json.h` builds all fixed keys of `W`. Each is always sent, `QNH` with `0` for unknown.
  NaN and Inf are sent as `0`, because ArduinoJson writes them as `null`. `LAT` and `LON` in `G` get the same check.
- Size: with every sensor at extreme values plus `UVI`, `WSPD` and `WGST`, `W` is longer than 244 bytes. The frame
  builder then drops from the end, so only these three optional keys can go. That was already so before the fix.
- Tests: three cases in `test/test_ble_json_frame` (missing key and `null` fail on the old behaviour); the pin in
  `test_alt_store_pins` now requires that `W` is built by this function.
- The other ALT-QNH omission rules are unchanged.
