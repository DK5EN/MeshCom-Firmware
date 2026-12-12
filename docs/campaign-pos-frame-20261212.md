# Campaign POS-CFG-01: configurable position frame (2026-12-12)

Concept: `~/Desktop/konzept-pos-frames-20261212.html` (stages 1 and 2; stage 3 "weather frame B on LoRa" deferred unless
the operator orders it). Run with `/orchestrate-waves`. Branch `fork-dev`, start `c0ee1798` plus the BACKLOG and plan
docs. The `v4.41a.12.13` tag was deleted unpublished; the release is cut after this campaign.

## Operator decisions (2026-12-12)

- Build the concept into the firmware now; release afterwards.
- Load figures: 20 weather nodes per area. Position frames always 2 hops (text 4), frame B too.
- Switch "battery, altitude, neighbours also with telemetry": default off.
- UV index only over LoRa as a MeshCom tag, not in the APRS-IS weather report.
- Reflector keeps name, comment and groups like MeshMap: last value, never forgotten (reflector repo, not this campaign).

## Waves

Revised after the plan critic (2026-12-12): setting key length, existing floors in `prod_lock.h`, wind in
`aprs_wx_format.cpp`, UV and wind windows reset by telemetry, `/S=` not on air before upstream and the reflector agree.

| Wave | Content                                                                                                                                                                                                                                                                                                                                                                                                                                        | Files (exclusive)                                                                                                                                                                                                                                                                                                                                                                                                     |
| ---- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| 1    | POS-NAN-01: a NaN drops only its tag (today `/T=` `/O=` kill the beacon, `loop_functions.cpp:5865`). Tag buffer never cut mid-value (`:5958-5980`). POS-PARM-01: setting `node_posparmk` (15-char ESP32 key limit, `settings_schema.cpp:116`), default off: with PARM set, `/B=` `/A=` `/N` stay. Sensor NaN inject hook for the bench. Gate builds LilyGo_T-Beam-1W                                                                           | `src/loop_functions.cpp` (tag block), `src/pos_ina226_tx.h`, `src/meshcom_settings.h`, `src/config_json.h`, `src/command_functions.cpp` (command, `--info`), `src/web_functions/web_setup.cpp`, `web_page_info.cpp` (info row), `src/test_inject.*`, `tools/regression.sh`, tests incl. `test_config_json`, `test_esp32_settings_nvs`, `test_nrf52_settings_paths`, `test_command_setters`, `settings_schema_lint.py` |
| 2    | Limits: `src/prod_lock.h` stays the one source (postime 300-86400, ptime 5-120); aprswxint (`settings_schema.h:149`) and the beacon spacing (`beacon_rate.h`) referenced, not copied. Load: per-field log line `[CFG];clamp;<key>;<old>;<new>` instead of the count (`esp32_flash.cpp:268`, `nrf52_flash.cpp:435`, `web_config.cpp:175`). Setters keep clamp-and-echo (app compatibility, `test_prod_lock:236`); the web field shows the floor | `src/prod_lock.h`, the three load sites, `test/test_prod_lock`, web field hint (wave 5)                                                                                                                                                                                                                                                                                                                               |
| 3    | UV tag `/S=`: decoder now (struct field `aprs_structures.h`, decoder `aprs_functions.cpp`, ref copy `test/test_aprs_pos_scan/aprs_pos_ref.h`, EXTUDP JSON `src/extern_tele_json.h`). Encoder behind a setting `node_uvtag`, default off, until upstream and the reflector agree; source = last reading (`wx_uv_last`), not the telemetry average; `#if defined(ENABLE_LTR390)`                                                                 | `src/loop_functions.cpp` (encoder line, after wave 1), `src/aprs_structures.h`, `src/aprs_functions.cpp`, `src/extern_tele_json.h`, ref copy, `tools/tests/test_lora_encoders_structure.py`, `docs/architecture/11-wire-format.md`, setting rows (serialized after wave 1 in `command_functions.cpp`)                                                                                                                 |
| 4    | APRS-IS weather report: wind speed `s` and gust `g` in mph from the reed anemometer (ENABLE_WIND); direction stays `...` (no direction sensor). Own averaging window for APRS-IS, independent of the telemetry reset (`loop_functions.cpp:7016`)                                                                                                                                                                                               | `src/aprs_wx_format.cpp/.h`, `src/aprs_is_client.cpp:279`, `src/wx_avg.h`, wind feed in `src/esp32/esp32_main.cpp`, `test/test_aprs_wx_format`                                                                                                                                                                                                                                                                        |
| 5    | Web card "Position frame" on the Position page: locked rows (position, symbol, battery, altitude, neighbours, groups), symbol table/code, comment, name, interval (new web setter `postime`, floor shown), weather-or-INA226 select, telemetry switch, UV tag switch, live preview with payload bytes, frame bytes and airtime (Semtech formula in mc.js from the radio settings). RAK flash measured after the first build; cap +8 KB         | `src/web_functions/web_page_setup.cpp` (webPositionCard), `web_setup.cpp` (postime row), `mc.js`, generated `web_assets.h`, web tests                                                                                                                                                                                                                                                                                 |

Order: 1, then 2 and 4 in parallel (disjoint), then 3 (after 1 in `loop_functions.cpp` and `command_functions.cpp`),
then 5. Each wave: `--changed` gate, advisor pass, commit, bench check.

## Not in this campaign

- Stage 3 (weather frame B on LoRa): deferred, concept recommendation.
- Per-tag "send on LoRa" switches: they change the frame, need a new persisted bitmask and receiver review; after stage 1.
- Reflector: keep name, comment and groups (`MeshCom-Reflektor/src/rakgw.cpp:996-998`), add `/S=` to the APRS-IS cut list
  (`meshcom_server.cpp:605-651`), decode `/S=`. MeshMap: UV field (missing = no value). Both are the operator's repos.
- Upstream coordination of the `/S=` letter before the first release that sends it.

## Acceptance

- Host gate `--stage 1,2` green, plus LilyGo_T-Beam-1W builds; RAK4631 flash at most 90 %.
- Default settings: the position frame of every bench node is byte-identical to today (preview on the Info page before
  and after).
- Default settings: byte-identical frame on every bench node (UV tag off by default).
- Bench per wave:
  - 1: injected NaN temperature drops only `/T=`, the beacon goes out; PARM set and switch on keeps `/B=` `/A=` `/N`.
  - 2: a stored `postime 120` loads as 300 with one `[CFG];clamp` line; `--postime 120` echoes 300.
  - 3: a frame with `/S=4.2` from a bench node (UV tag on) decodes on another node and in the EXTUDP JSON; old firmware
    ignores it. Phone app reading of the frame: operator check.
  - 4: the `[APRS-IS]` weather line shows `s` and `g` filled, direction `...` (needs a wind sensor; else host test only).
  - 5: Chrome at 1280 and 390 px, light and dark; preview bytes equal the payload length of the next beacon.

## Status

- 2026-12-12: plan revised after the critic; operator go with: UV tag decoded now, encoder off by default (`node_uvtag`);
  setters keep clamp-and-echo; frame B deferred.
- Wave 1 start: HEAD `c0ee1798`, tree: campaign and BACKLOG docs only.
- Wave 1 done: NaN drops only its tag (incl. INA226 `/U=` `/I=`), whole-tag assembly (`src/pos_tag_assemble.h`),
  `node_posparmk` (`--posparmkeep`, web `posparmk`, `--info`, Info row), INSTRUMENT hook `--injecttempnan` inside
  PositionToAPRS, gate builds LilyGo_T-Beam-1W. Advisor: 1 must-fix (hook missed the beacon) + 3 should-fix, all
  applied by the orchestrator. `--changed` green after the variant-ini baseline update. Builds: Heltec 54.7 %, T-Beam
  57.6 %, RAK 87.9 %, T-Beam-1W 55.3 % flash. Bench check open.
