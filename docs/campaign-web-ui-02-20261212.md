# Campaign WEB-UI-02 + TELE-WEB-02 (2026-12-12)

One campaign (operator D9) for the web UI cleanup and the telemetry card. Concepts:
[concept-web-ui-cleanup-20261212.md](concept-web-ui-cleanup-20261212.md),
[concept-tele-web-02-20261212.md](concept-tele-web-02-20261212.md). Run with `/orchestrate-waves`. Branch `fork-dev`,
start `24b50b42` (clean tree).

**Status 2026-12-12: closed on fork-dev; the `v4.41a.12.13` tag was deleted unpublished** (T-Beam-1W build break, fixed). Wave 3 added the operator review fixes, OTA-BTN-01 (`b1f25a15`), INA226 transmit default off, the APRS-IS weather and analog cards, and the T-Beam no-battery fix. Follow-ups: HEAP-TBEAM-01, POS-PARM-01, POS-NAN-01, POS-CFG-01 (BACKLOG).

## Operator decisions of 2026-12-12 (on top of the concepts)

- **Goal:** slimmer web interface. Merge redundant parts, one place per setting. The orchestrator decides the merges
  and lists every one in the wave report.
- **DM filter (D1):** one command, the existing `--nopmother on/off` (node_sset3 0x8000), extended so foreign DMs
  (neither to nor from the own call, not a group or `*`) reach no output path: EXTUDP peer (McApp, today the only
  leak), phone (BLE, App Link), web, display, KISS clients. Relaying over LoRa and the gateway upload stay unchanged.
  Web switch in the Groups card, info row. Default stays off (bit polarity, deployed fleet).
- **Position precision (D2):** rounding applies to the LoRa position beacon, the Track frame and APRS-IS. Not to the
  NBR own row, phone MH data, display or info page.
- **Info page:** full mirror of the setup values in setup order, laid out compactly.
- **Flash budget:** the campaign may take RAK4631 to at most 90 % flash. If the telemetry card alone costs more than
  6 KB on RAK4631, nRF52 gets it without drag (arrows and Enter only).
- **DK5EN-98:** the real-surface target. OTA flashes as often as the Chrome check needs, each after a green gate. No
  setting is saved on DK5EN-98 in Chrome.
- **Permissions pre-approved:** commit on fork-dev, `pio test -e native_*`, `tools/regression.sh`, node JS tests,
  `gen_web_assets.py`, `extract_live.py`, Heltec V3 build, `webflash.py`, Chrome on DK5EN-98.

## Bug status at start

| Item                         | State                                                                                                         |
| ---------------------------- | ------------------------------------------------------------------------------------------------------------- |
| WiFi TX power (3 issues)     | fixed in `9f28e7e1` (v4.41a.12.12); wave 0 scout checks for import paths other than `web_config.cpp`          |
| `--txfreq` float/double edge | open: `command_functions.cpp` txfreq branch, same at start/end frequency; refusal is `printfdeb` only. Wave 1 |
| TELE-WEB-01 card title       | open; removed with the telemetry card (wave 2)                                                                |
| Foreign DMs at McApp         | open: EXTUDP forwards everything unless `--nopmother on`; becomes the D1 all-paths filter. Wave 1             |

## Waves

| Wave | Content                                                                                                                                                                                                                     | Writers (Sonnet 5.5 medium) |
| ---- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | --------------------------- |
| 0    | Mechanical split of `web_functions.cpp` into `web_page_{setup,info,wx,pins,mailbox}.cpp` + `web_page_common.h`, all path-reading suites and lints follow. Scouts: redundancy list, DM path map, settings bits, wave-1 recon | 1                           |
| 1    | B command/settings (txfreq, KISS guard, posprec setter, nopmother scope), C1 payload golden rig, D DM filter apply, E `telApplyAll` + handler, F telemetry JS                                                               | 5                           |
| 1.5  | C2 side-effect-free position/telemetry builders, precision applied                                                                                                                                                          | 1                           |
| 2    | A setup re-layout + slimming, B `mc.js`, C info page + frames, D WX + pins, E mailbox store node                                                                                                                            | 5                           |
| 3    | Heltec V3 build, OTA DK5EN-98, Chrome check, rendering fixes, final gate, review, docs                                                                                                                                      | orchestrator                |

## Wave state

- Wave 0: done, commit `7eee254d` (pure move, 13 function bodies sha256-equal; `--changed` PASS 52 steps, Unity
  314/314, five board links). Advisor skipped (mechanical).
- Wave 1: started at `7eee254d`. Writers: B command/settings (txfreq, KISS refuse, `--posprec`, `node_pospre`),
  C precision apply (sendPosition, APRS-IS WX), D foreign-DM predicate (sendExtern, queueKiss), E `telApplyAll` +
  `telemetry` handler, F telemetry card JS. Orchestrator pre-step: `src/pos_precision.h`, suites
  `test_pos_precision` and `test_dm_foreign` registered in `[env:native]`. Gate adds WSP rows posprec, dht (setter),
  lps33, bmp390.

## Wave 0 recon (scouts, 2026-12-12)

**DM paths.** Foreign DMs leak only to EXTUDP (`sendExtern`, gated by `--nopmother`) and KISS TCP (`queueKiss`,
kiss_functions.cpp:460, no gate; LoRa RX lora_functions.cpp:1897, server RX udp_frame.cpp:240 via
`udpPlatformKissTap`). Phone ring (BLE, App Link, web messages), display and T-Deck are already gated by
`gwUdpTextForNode` / `CheckOwnGroup`. Plan W1d: one predicate `gwTextIsForeignDm(dst, src, ownCall)` in
`gw_phone_route.h`, called in `sendExtern` (replaces the inline block extudp_functions.cpp:1095-1120) and in
`queueKiss`; keep `CheckGroup` (any numeric group) for both. Never filter before `bUDPtoLoraSend`,
`gwUdpRxEnqueue`, `addLoraRxBuffer`, `SendAckMessage`; {SET}/{CET}/{MCP} untouched.

**Slimming list (orchestrator decides, wave 2 executes, each merge listed in the wave report).**

| #   | Item                                                                                    | Est. flash  | Wave / owner |
| --- | --------------------------------------------------------------------------------------- | ----------- | ------------ |
| 1   | MCP23017 page merged into the Pins page (`pn_mcp` table); route, nav button go          | 3 KB        | 2 D          |
| 2   | Charge LED only on the Pins page; setup shows a hint                                    | small       | 2 A          |
| 3   | Setup card header helper `setupCardOpen/Close` (14 copies)                              | 3 KB        | 2 A          |
| 4   | Info `infoOnOff(label, bool)` helper (42 rows), lint adapted                            | 1.5 KB      | 2 C          |
| 5   | Info rows merged per sensor/feature (gateway, INA226, analog); WX/Position drop repeats | 1 KB        | 2 C / 2 D    |
| 7   | mc.js twins: RA/WP password blocks one `pwSet(prefix)`; `tdMark`/`tdSet` removed; fetch | 2 KB JS     | 2 B          |
| 8   | Segmented-button row helper `segRow` (8 copies)                                         | 1.5 KB      | 2 A / 2 D    |
| 9   | Dead code: `_create_setup_led_mode_element`, commented rows                             | up to 0.4KB | 2 A          |
| 10  | Dead CSS `.font-large`, `.font-xlarge`                                                  | 80 B        | 2 A          |
| 11  | `_create_setup_numberinput_element` goes with the TX power dropdown                     | 0.4 KB      | 2 A          |
| 12  | Select checkmark button helper; hint paragraphs as CSS class `.hint`                    | 0.8 KB      | 2 A          |
| 13  | Text input helper with "empty sends none" (replaces TELE-WEB-01 hand-built rows)        | 0.5 KB      | 2 A          |

**Wave-1 recon.**

- Precision storage: no free bits in sset..sset4 (bits above 15 are clamped by config import). New member
  `M(int, node_pospre, 0)` next to `node_relaynoise` in `meshcom_settings.h` (key-based store, no layout shift);
  `config_json.h` X row 0..4; `settings_schema.h`; `test_settings_members`; nRF52 BLE v1 image frozen, unchanged.
- Precision apply: round in `sendPosition()` before `PositionToAPRS()` (LoRa beacon and Track, both through
  sendPosition) and in the APRS-IS WX body (`aprs_is_client.cpp` ~279, uses node_lat/lon). APRS-IS sends no
  separate position frame. `sendAPPPosition()` (phone) stays exact (operator: phone not rounded).
- Golden of PositionToAPRS: extract rig too costly (300 lines of deps). Rounding goes into pure
  `src/pos_precision.h` with host tests; call sites pinned by source grep. The D5 builder split (wave 1.5) needs
  its own rig decision before dispatch.
- WiFi TX power: no unsanitized writer on ESP32; nRF52 BLE v1 write stores unsanitized but has no WiFi. Closed.
- KISS auth: command_functions.cpp:3912-3921, password test `node_passwd[0]` not 0 and not ' '.
- txfreq: :6918-6940, start/end :7081/:7103; test pattern test_radio_units.cpp:205-217 (pure header).
- Web: `dht` WSP_INT_RO (web_setup.cpp:101); `--lps33` and `--390` setters exist, no WSP rows.

**Wave 1.5 design (D5 frame preview, decided by the orchestrator from the scout of 2026-12-12).**

- Position: `PositionToAPRS()` gets a trailing `bool dryRun = false` (skips only `posTextDropRecord` and the Serial
  drop marker, loop_functions.cpp ~5990-5994) and an optional out parameter for the dropped-text info. New
  `String buildOwnPositionPayload(bool dryRun, int *dropped)` in loop_functions.cpp gathers the same 14
  meshcom_settings fields the periodic path passes (esp32_main.cpp ~5500-5532), applies `posPrecisionRound`, calls
  PositionToAPRS. The periodic/command non-track sendPosition path uses the same argument set (source-grep pins it).
- Telemetry: `sendTelemetry()` gets a dry-run mode with a forced frame index that renders the frame text into a
  caller buffer and returns before enqueue, `iNextTelemetry++`, the wx mean/gust reset and the SOFTSER wipe. No
  copy of the keyword chain on the web side.
- Info page shows "Position frame" (payload, bytes, dropped texts) and "Telemetry frame" (next PARM/UNIT/T#).
- Setup contracts for wave 2: lat/lon inputs send their displayed text back (setvalue), so the 4-decimal display
  must be a separate read-only element or a rounded value that is never written back; KISS Auth greying uses
  `raSt()`'s `/rmstatus` `j.pw`; `_create_setup_switch_element` has no disabled parameter (add one); MCP23017 page
  and pins page write the same `mcpio/mcpout/mcpname` params, `mcpclear` only on the MCP page (move it).
- Wave 2 carry-over from W1-F: `loadPage()` (web_functions.cpp) must call `telInit()` after `innerHTML` (like the
  `mcCardsApply` hook); drop the useless `DOMContentLoaded` line in mc.js. mc.css needs `.telrow`, `.telchip.teldis`,
  `#telstat.telerr`, visible `:focus` on chips/row inputs/buttons. Script 6.2 KB source (target 5 KB): measure
  RAK4631 flash at gate 1 before deciding on the no-drag fallback.
- Wave 1 gate 1 (2026-12-12): writers B-F done; orchestrator added WSP rows `dht` (settable inside `OneWire_GPIO`),
  `lps33` (`#if LPS33`), `bmp390` (`ENABLE_BMP390`), branches `posprec` and `nopmother`, schema lint 188, triage
  addendum, regenerated assets. `--changed`: Unity 5106 cases, 2 failed (ext_reg POSPRE key), producer lint
  (fixed), suite inventory (pending). RAK4631 flash 87.3 % (from 86.7 %). Advisor (Opus): REWORK, 2 must
  (lora_setchip.cpp boot band check, KISS SSID own-match) + 3 should (POSPRE to SN2, KISS auth without password via
  boot/clear, MCP23017 bit labels 6..13 kept on web save — orchestrator decision: keep them). Rework R1/R2 running
  (Sonnet high).
- Wave 1 gate 2: rework R1/R2 done (red before, green after), advisor re-pass APPROVED; `--changed` Unity 174 envs
  5116 cases 0 failed, five board links (RAK4631 87.4 %, Heltec V3 54.5 %), golden selftest 49 green after the env
  golden regen; orchestrator mutation check: txfreq tolerance 0 -> 2 failed, restored -> 22 passed. Committed.
- Next: wave 1.5 (D5 frame preview builders, design above), then wave 2.

## Next dispatch: wave 1.5 and wave 2 together (6 writers, disjoint files)

Fixed API (declared in `src/loop_functions.h` by writer P, called by writer C):

- `String buildOwnPositionPayload(bool dryRun, char *dropped, size_t droppedLen);` payload text as it would go out
  now (non-track path, same 14 fields as the periodic sendPosition caller, precision applied); `dropped` gets the
  names of texts the 100-byte budget dropped ("" if none). dryRun = no drop-state record, no Serial marker.
- `bool telemetryPreview(char *out, size_t outLen);` text of the next telemetry frame (PARM/UNIT/EQNS/BITS/T#) for
  ID 0 without advancing iNextTelemetry, without the wx reset and the SOFTSER wipe; false if telemetry is off.

| Writer | Exclusive files                                                                                                      | Content                                                                                                                                                      |
| ------ | -------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| P      | `src/loop_functions.cpp`, `src/loop_functions.h`, new source-grep suite                                              | D5 builders above; send paths call the same code; beacon bytes unchanged                                                                                     |
| A      | `src/web_functions/web_page_setup.cpp`, `src/web_functions/web/mc.css`                                               | concept section 3 card order, telemetry card markup (contract in TELE concept + W1-F CSS list), slimming items 2, 3, 8-13, switch helper with disabled state |
| B      | `src/web_functions/web/mc.js` (not the TELE block), `tools/webgui_*_test.js`                                         | RM password repeat via shared `pwSet`, via row, KISS greying (`/rmstatus` `j.pw`), TX power select, pins JS, slimming item 7, drop `DOMContentLoaded` line   |
| C      | `src/web_functions/web_page_info.cpp`, `test/golden/info_switch_lint.py`                                             | info page in setup order, compact (`infoOnOff` helper), missing values, frame preview rows, slimming items 4-5                                               |
| D      | `src/web_functions/web_page_wx.cpp`, `src/web_functions/web_page_pins.cpp`                                           | WX order + UV + wind rows; pins own all GPIO numbers; MCP23017 page merged into pins (`mcpclear` moved)                                                      |
| E      | `src/web_functions/web_page_mailbox.cpp`                                                                             | store node settings block moved from setup (A deletes it there)                                                                                              |
| orch.  | `web_functions.cpp` (route, nav, `loadPage` `telInit()` hook), `web_setup.cpp`, `web_assets.h`, goldens, lints, docs | integration at the gate                                                                                                                                      |

Wave 2 writers may build `heltec_wifi_lora_32_V3` through `/tmp/piolock.sh` (one at a time). Gate: setup + info
together (info_switch_lint), producer_match_lint inventory before/after, advisor + UI lens, then wave 3 (Heltec V3
OTA to DK5EN-98, Chrome at 1280 px and narrow, no setting saved).

- Wave 2 started 2026-12-12 at `4acaf349` with writers P, A, B, C, D, E (Sonnet medium). Orchestrator pre-step:
  `_create_setup_switch_element` got a trailing `bool disabled = false`; suite `test_frame_preview` registered.
- Wave 2 gate (2026-12-12): writers P, A-E done; orchestrator: MCP23017 route serves the pins page, nav button gone,
  `telInit()` in `loadPage`, web_diff whitelist js-039/mut-189 (intended), `test_frame_preview` registered. Fixer:
  mc.css order (rm test slices the tail), four tests adapted to intended changes, numberinput helper deleted.
  Advisor: frames byte-identical, dry run side-effect free, no setting lost; must-fix via field lock. UI lens: 4 must
  (via lock, disabled look, collapsed cards tabbable, accessible names), 10 should (focus, orange/brown colours,
  labels, info order/duplicates, symbol escaping, telemetry UX). Rework RJ (mc.js), RS (setup + mc.css), RI (info)
  running (Sonnet high). Decision: Charge LED stays Pins-only (slimming item 2), concept 3.3 superseded.
- Wave 2 done: rework RJ/RS/RI + advisor re-pass APPROVED; full gate `--stage 1,2`: Unity 174 envs 5122 cases 0
  failed, pytest 2413 passed (1 stale live extract, regenerated and re-run green), golden selftest green after env
  golden regen, suite inventory regenerated; five board links, RAK4631 flash 87.5 %, Heltec V3 54.5 %. Committed.
- Follow-ups (not blocking): card open state keyed by title (renamed cards start closed once); Remote page card
  toggles lack aria-label; info page prints node_dns / NTP server unescaped (pre-existing); uic_button overload with
  aria-label (today `_setup_check_caption` names the icon); slimming item 8 (segmented-button helper) deferred
  because tests render those printf literals; `--fs-xl` pinned by webgui_theme_test.
- Next: wave 3 — Heltec V3 build, OTA to DK5EN-98, Chrome check (1280 px and narrow), no setting saved.
- Wave 3 (Chrome on DK5EN-98, operator review live): OTA flashes 13:38, 13:54, 14:11. Fixed: via check button width,
  label case, LPS33/BMP390 hint per board, mailbox table scrolls on narrow screens, WX hides 0.0 values without a
  sensor, narrow (380 px) grid overflow (auto update select, config file input), Hardware row restored (webflash.py
  contract; the merge broke the OTA hardware check), lat/lon 4 decimals on info, MTU in IP network, sensors A-Z on
  setup/info/WX, Mesh and gateway after Station, groups card on the Messages page, userbutton gestures explained,
  info network strings escaped. Real-input lens: no must/should. Full gate `--stage 1,2` green before these fixes;
  `--changed` green after (live extract regenerated). Note: the 14:11 flash went out before the stale live-extract
  step was seen red; the step concerned a generated test file only, re-run green.
- Open (operator 2026-12-12): APRS-IS weather card; analog atten/filter/alpha on boards with ANALOG_PIN; temp offsets
  to the WX page; DK5EN-1 (Heltec V3 on USB, Meshtastic before): erase, flash, GPS/sensor check.
