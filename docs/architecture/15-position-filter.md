# 15 — Position and altitude filter

How the node turns GPS fixes into the position and altitude it sends. Code: `src/pos_filter.*`, `src/pos_grid_hold.*`,
`src/pos_pipeline.*`, `src/gps_filter.*`, `src/alt_fusion.*`, called from `WZ_GPS_Loop()` in `src/gps_functions.cpp`.

## Why

The position packet rounds to a grid of about 18.5 x 12.4 m (0.01 arc minute at 48 degrees north). A resting receiver
wanders 5 to 30 m from multipath, and that error stays correlated for 60 to 120 s, so a short average does not help. The
filter cannot remove the grid; it keeps a standing node inside one grid cell.

## Horizontal position (`pos_filter`)

| Mode    | Selected by   | Model                                                                                             |
| ------- | ------------- | ------------------------------------------------------------------------------------------------- |
| `FIXED` | `--track off` | Average weighted by HDOP with a window that grows up to 30 min (`POS_KF_FIXED_TAU_S`).            |
| `TRACK` | `--track on`  | Constant velocity Kalman filter with position and Doppler speed; zero speed update below 0.5 m/s. |

- **Measurement noise:** sigma per axis = 4 m x max(HDOP, 0.8) / square root of 2.
- **Gate:** a sample within 50 m of the estimate is always accepted (`POS_KF_GATE_MIN_M`); beyond that it must pass
  d2 <= 13.8. After 60 s of rejected samples the filter restarts on the current one.
- **Motion detection in `FIXED`:** the node counts as moving after 10 s of net evidence of at least 0.5 m/s, or after 15 s
  outside a radius of 40 to 60 m (adapted to the site). While moving, the `TRACK` model runs. It counts as standing again
  after 120 s within 30 m.
- **Output hold:** while standing, the sent value changes cell only when it is 0.3 cells past the border
  (`POS_GRID_HYST`).

## Calling rules

- Read `isUpdated()` before the values: reading clears the flag.
- Feed the filter once per new fix, and keep the time step running for every result except `POS_KF_SKIP`.
- A manual position resets the filter only if the position really changed.
- `--gpsfilter off` passes the raw position through. It is not saved: a reboot switches the filter on again.

## Altitude

Only while `--track off`; with `--track on` the filters are reset and the raw GPS altitude is used.

1. **Kalman filter** (`gps_filter`): time constant about 7 min, a jump of more than 30 m is rejected, 60 rejects in a row
   restart it.
2. **Barometer fusion** (`alt_fusion`, BMx280 builds): output = GPS estimate low-passed over 30 min plus the short-term
   part of the barometer (`ALT_FUSION_TAU_MS`). A constant barometer offset cancels.
3. The barometer's reference is set to the settled GPS altitude, or to the stored altitude if that is close. BMx280,
   BME680 and BMP390 compute their altitude against this local reference, but only the BMx280 value is fused into the
   GPS altitude.

## Measured

- Heltec V3, standing, 2 h (bench, 2026-10-17): 11 grid cell changes in the sent position against 119 with the raw
  position, including one false "moving". About 1 to 2 false triggers per day are expected at that site; the 40 m radius
  stays (operator).
- Altitude, standing, 2 h (2026-09-06): standard deviation 6.6 m as sent, against 17 m before. A replay of the same run
  with a 2 h fusion time constant gave 3.6 m. 30 min is shipped, because a longer constant lets more weather drift through
  (not repeated on the bench).

## Rejected

- Weighting the altitude measurement noise with HDOP: HDOP stayed at 1.0 to 1.9 during excursions of 60 m.
- Storing the barometer reference pressure in the settings.

## Open

- RAK4631 and FakeTec read their GPS outside `WZ_GPS_Loop()` (`getGPS()`) and use neither filter.
- The nRF52 side of the barometer reference and a drive with pressure data were never checked.
