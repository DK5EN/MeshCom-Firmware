# Campaign WEB-UI-02 + TELE-WEB-02 (2026-12-12)

One campaign (operator D9) for the web UI cleanup and the telemetry card. Concepts:
[concept-web-ui-cleanup-20261212.md](concept-web-ui-cleanup-20261212.md),
[concept-tele-web-02-20261212.md](concept-tele-web-02-20261212.md). Run with `/orchestrate-waves`. Branch `fork-dev`,
start `24b50b42` (clean tree).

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

| Item                         | State                                                                                                                         |
| ---------------------------- | ----------------------------------------------------------------------------------------------------------------------------- |
| WiFi TX power (3 issues)     | fixed in `9f28e7e1` (v4.41a.12.12); wave 0 scout checks for import paths other than `web_config.cpp`                          |
| `--txfreq` float/double edge | open: `command_functions.cpp` txfreq branch, same at start/end frequency; refusal is `printfdeb` only. Wave 1                  |
| TELE-WEB-01 card title       | open; removed with the telemetry card (wave 2)                                                                                |
| Foreign DMs at McApp         | open: EXTUDP forwards everything unless `--nopmother on`; becomes the D1 all-paths filter. Wave 1                              |

## Waves

| Wave | Content                                                                                                                                                                                                                                       | Writers (Sonnet 5.5 medium) |
| ---- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | --------------------------- |
| 0    | Mechanical split of `web_functions.cpp` into `web_page_{setup,info,wx,pins,mailbox}.cpp` + `web_page_common.h`, all path-reading suites and lints follow. Scouts: redundancy list, DM path map, settings bits, wave-1 recon                    | 1                           |
| 1    | B command/settings (txfreq, KISS guard, posprec setter, nopmother scope), C1 payload golden rig, D DM filter apply, E `telApplyAll` + handler, F telemetry JS                                                                                | 5                           |
| 1.5  | C2 side-effect-free position/telemetry builders, precision applied                                                                                                                                                                           | 1                           |
| 2    | A setup re-layout + slimming, B `mc.js`, C info page + frames, D WX + pins, E mailbox store node                                                                                                                                            | 5                           |
| 3    | Heltec V3 build, OTA DK5EN-98, Chrome check, rendering fixes, final gate, review, docs                                                                                                                                                        | orchestrator                |

## Wave state

- Wave 0: started 2026-12-12, HEAD `24b50b42`, tree clean.

## Wave 0 recon (scouts, 2026-12-12)

**DM paths.** Foreign DMs leak only to EXTUDP (`sendExtern`, gated by `--nopmother`) and KISS TCP (`queueKiss`,
kiss_functions.cpp:460, no gate; LoRa RX lora_functions.cpp:1897, server RX udp_frame.cpp:240 via
`udpPlatformKissTap`). Phone ring (BLE, App Link, web messages), display and T-Deck are already gated by
`gwUdpTextForNode` / `CheckOwnGroup`. Plan W1d: one predicate `gwTextIsForeignDm(dst, src, ownCall)` in
`gw_phone_route.h`, called in `sendExtern` (replaces the inline block extudp_functions.cpp:1095-1120) and in
`queueKiss`; keep `CheckGroup` (any numeric group) for both. Never filter before `bUDPtoLoraSend`,
`gwUdpRxEnqueue`, `addLoraRxBuffer`, `SendAckMessage`; {SET}/{CET}/{MCP} untouched.

**Slimming list (orchestrator decides, wave 2 executes, each merge listed in the wave report).**

| #  | Item                                                                                      | Est. flash  | Wave / owner |
| -- | ----------------------------------------------------------------------------------------- | ----------- | ------------ |
| 1  | MCP23017 page merged into the Pins page (`pn_mcp` table); route, nav button go            | 3 KB        | 2 D          |
| 2  | Charge LED only on the Pins page; setup shows a hint                                      | small       | 2 A          |
| 3  | Setup card header helper `setupCardOpen/Close` (14 copies)                                | 3 KB        | 2 A          |
| 4  | Info `infoOnOff(label, bool)` helper (42 rows), lint adapted                              | 1.5 KB      | 2 C          |
| 5  | Info rows merged per sensor/feature (gateway, INA226, analog); WX/Position drop repeats   | 1 KB        | 2 C / 2 D    |
| 7  | mc.js twins: RA/WP password blocks one `pwSet(prefix)`; `tdMark`/`tdSet` removed; fetch   | 2 KB JS     | 2 B          |
| 8  | Segmented-button row helper `segRow` (8 copies)                                           | 1.5 KB      | 2 A / 2 D    |
| 9  | Dead code: `_create_setup_led_mode_element`, commented rows                               | up to 0.4KB | 2 A          |
| 10 | Dead CSS `.font-large`, `.font-xlarge`                                                    | 80 B        | 2 A          |
| 11 | `_create_setup_numberinput_element` goes with the TX power dropdown                       | 0.4 KB      | 2 A          |
| 12 | Select checkmark button helper; hint paragraphs as CSS class `.hint`                      | 0.8 KB      | 2 A          |
| 13 | Text input helper with "empty sends none" (replaces TELE-WEB-01 hand-built rows)          | 0.5 KB      | 2 A          |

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
