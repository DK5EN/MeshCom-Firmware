# T-Deck map: stuck at the widest zoom, no personal default view (TD-38)

Status 2026-12-17: analysed from the code, not yet measured on the bench. Backlog row `TD-38`,
campaign IMPL-1217.

## Summary

- The T-Deck SD map almost always opens at the widest zoom of the map set.
- Cause: two defects from the original SD map feature (upstream #1087 and #1095). At boot the map
  is composed for 0°/0° (no GPS fix yet, no fallback to the node position), and the missing-tile
  fallback then overwrites the user's zoom for good.
- Plan: fix both defects, open at a view of about 50 km around the own position, and keep the
  last zoom and view centre across reboots.

## Symptom

Operator report: on the T-Deck the map always defaults to the most zoomed-out view. Zooming in
works, but after a reboot (and often after a pan off the covered area) the map is back at the
coarsest level.

## Root cause

The start zoom is 8 (`src/t-deck/tdeck_sdmap.cpp`, `sdmap_zoom = 8`, about 130 km across). Two
defects undo it:

1. **Boot composes the map at 0°/0°.** `set_map()` (`src/t-deck/lv_obj_functions.cpp`) runs at
   boot (`src/t-deck/tdeck_main.cpp`, before the first GPS fix). It takes the centre only from
   `gpsData`; unlike `tdeck_map_zoom()`, `tdeck_map_pan()` and `tdeck_map_recenter()` it has no
   fallback to `nodeSignedLat()`/`nodeSignedLon()`. `sdmap_lastKnownLat/Lon` are still 0.0, so
   the first compose is for the Gulf of Guinea.
2. **The zoom fallback is permanent.** `sdmap_refresh()` (`src/t-deck/tdeck_sdmap.cpp`, block
   "Zoom fallback: the tile under the own position must exist") steps `useZoom` down until the
   tile under the centre exists, then writes `sdmap_zoom = useZoom`. At 0°/0° the only tile that
   exists is the coarsest one of the set, so the user's zoom is lost. Every later refresh starts
   from there. The loop also runs down to `SDMAP_MIN_ZOOM` (0) instead of the set's own minimum
   (`sdmap_setMinZoom[]`). A pan off the covered area ratchets the zoom down the same way.

Minor, same area: the 30 s tile-boundary poll in `src/esp32/esp32_main.cpp` falls back to the raw
`meshcom_settings.node_lat`/`node_lon` (magnitudes without hemisphere). The branch is unreachable
today (guarded by a non-zero GPS fix), but it should use `nodeSignedLat()`/`nodeSignedLon()` like
the other fallbacks (upstream #1284).

## Provenance

| Date       | Change                                       | Author  | Relevance                                                                                                    |
| ---------- | -------------------------------------------- | ------- | ------------------------------------------------------------------------------------------------------------ |
| 2026-08-20 | #1087, `55f6132d` (merged 2026-08-21)        | Bigopus | SD map feature; `set_map()` takes the centre from the GPS fix only (defect 1).                               |
| 2026-08-23 | #1095, `5eb63e81` (merged 2026-08-25)        | Bigopus | Adds the missing-tile zoom fallback including `sdmap_zoom = useZoom` (defect 2).                             |
| 2026-08-25 | `88b29fb6`                                   | Bigopus | Repairs a truncated `sdmap_refresh()`; restores the fallback unchanged (`git blame` points here).            |
| 2026-09-01 | #1115, `2e874921`                            | DK5EN   | Viewport compose, pan, G01 fix (`tdeck-findings-20260828.md` section 5). Kept the fallback, added a comment. |
| 2026-10-04 | `4c905ea0` (TD-09 tile cache, TD-15 markers) | DK5EN   | Fallback untouched.                                                                                          |

Why #1115 did not catch it: the 2026-08-29 check measured centring (`center_err` 0/0 at zoom 3-9)
with a known position via `--mapzoom`. A reboot without GPS fix was not part of it.

Both defects are in `upstream/dev`, so the fix is an upstream PR candidate.

## Plan

### 1. Fix the defects

- `set_map()` gets the same centre chain as the other paths: GPS fix, then the node position, then
  the saved view (step 3).
- The fallback zoom in `sdmap_refresh()` is used for that one compose only. `sdmap_zoom` (the
  user's zoom) is no longer overwritten. The search stops at the active set's minimum zoom.
- With no position at all (no fix, no node position, nothing saved), the map stays empty with the
  "no data" label instead of composing 0°/0°.
- The boundary poll fallback uses the signed node position.

### 2. Default view of about 50 km

Tiles exist only at integer zoom levels; each level halves the width. At 48° latitude and a map
viewport of about 300 px:

| Zoom | Width across the screen |
| ---- | ----------------------- |
| 9    | about 60 km             |
| 10   | about 30 km             |

A helper picks the zoom whose screen width is closest to 50 km for the current latitude
(`round(log2(156543.03 * cos(lat) * view_px / 50000))`), clamped to the active set's zoom range.
It applies only when no saved zoom exists. In Central Europe this gives zoom 9.

### 3. Persist zoom and view centre

- Stored: zoom, view centre (panned point or last own position), a format version.
- Storage: a separate NVS namespace for the T-Deck map on its own `Preferences` instance, the
  pattern of the `Counters` namespace in `src/esp32/esp32_flash.cpp`. Not in the shared settings
  schema (`settings_schema.h`, `specs/manifest.json`): no schema churn, no web exposure.
- Flash wear: write about 5 s after the last zoom or pan step, or when the map tab is left, and
  only when the value changed. A held pan key does not write per step.
- Restore at boot:
  - zoom: always restored, clamped to the active set's range;
  - centre: live GPS fix if present, else the node position, else the saved centre (the saved centre
    only matters for a node without a position; it is restored as the view centre, never as the own
    position).
- A pan is not restored across a reboot (GPS wins at boot). It still survives tab and map-set
  switches as today (TD-07).

### 4. Tests and proof

- Pure helpers in an Arduino-free header (pattern `src/t-deck/pos_persist.h`): zoom for a target
  width, clamp to the set range, fallback zoom without side effect, validation of a stored record.
- New host suite `test/test_tdeck_mapview` (register the env, `python3 tools/suite_map.py --write`).
  Regression case: boot without fix and without saved view, centre 0°/0°, must not change the
  user zoom; fails on the current code.
- Gate: `tools/regression.sh --changed`; full host gate before the IMPL-1217 PR.
- Bench, DK5EN-14 (T-Deck Plus): after a reboot without fix the log line
  `[ SDMAP ]...Karte zusammengesetzt: zoom N ... from=setmap` shows the saved zoom; after a fix the
  map centres on the own position at the same zoom; a pan off the covered area does not lower the
  zoom permanently.

## Defaults taken (operator may override)

The operator asked for this to be implemented now; these three choices were proposed and are taken
as defaults until the operator says otherwise:

- Default zoom 9 (about 60 km), the level closest to 50 km.
- GPS fix wins at boot; a manual pan is not restored after a reboot.
- One saved zoom for all map sets, clamped per set.
