# Campaign POSFRAME-BUILDER (2026-12-13)

Status: APPROVED 2026-12-13 ("go"), wave 1 running. Wave-1 start snapshot: HEAD `39aa2f18`, untracked `docs/mcapp-settings-readback-request-2026-12-13.md` (foreign, never commit). Branch `fork-dev`, start HEAD `39aa2f18`.

Spec source: the operator-approved mock `~/Desktop/mock-position-frame-sensor-data-20261213.html` (not in
the repo) and the decisions below.

## Decisions (operator, 2026-12-13)

| #   | Decision                                                                                                                                                                                                                                                                                                    |
| --- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| D1  | Card "Position frame and Sensor Data" on the Position page; the frame builder sits above the preview and reuses the telemetry builder (chips, rows, up/down/remove, bar, command preview, status line).                                                                                                     |
| D2  | Mandatory parts: position, /B= battery, /A= altitude, /N neighbours, /R= groups. Sent whenever the node has a value; "not available" otherwise. Cannot be removed or moved.                                                                                                                                 |
| D3  | Optional: comment and name (from their fields), and the selected values in the selected order: press /P, hum /H, temp /T, onewire /O, baroalt /F, qnh /Q, gasres /G, co2 /C, vbus /U, vcurrent /I, uvindex /S.                                                                                              |
| D4  | Tag order is free (comment and name stay before the tags); every receiver parses tags order-independently (firmware, reflector, server, app, MCProxy; map uses server JSON).                                                                                                                                |
| D5  | Budget: comment + `#name` + all tags at most 100 bytes (POS_TEXT_BUDGET), counted with each value at its longest. Over budget: rows red, Total row red, save refused (web and console).                                                                                                                     |
| D6  | Longest values (widths; clamp ranges in Wave 1 notes): temp -55.0, press and qnh 1100.0, gasres 9999.9, co2 8192, vbus 36.00, vcurrent -3200.0, baroalt -500, neighbours 99. Each value is clamped to its range before formatting.                                                                          |
| D7  | **Reversed 2026-12-13 (POS-VKEY-01).** /V= was dropped from every frame in `v4.41a.12.14`; the MeshCom server picks the APRS-IS telemetry set by it and sends INA226 telemetry only with /V=5 (server review RV-14). Restored: classic frame byte-identical, builder frame derives it from the kept values. |
| D8  | QNH may be sent with BME680/CCS811 when selected (today's suppression goes for builder frames).                                                                                                                                                                                                             |
| D9  | Temperature swap: the select in the builder rows sets `--tempswap`; the "Main sensor is sent as" switch leaves the WX page and the Temperature card. Offsets stay.                                                                                                                                          |
| D10 | `--inatx`, `--posparmkeep`, `--uvtag` stay as console commands that edit the selection; their switches leave the web page.                                                                                                                                                                                  |
| D11 | Interval: web page offers 15, 20, 30 (default), 45, 60 min; the console `--postime` stays free (no rounding, no refusal).                                                                                                                                                                                   |
| D12 | Upgrade: a node keeps today's frame until the admin saves the builder; from then on the limits apply.                                                                                                                                                                                                       |
| D13 | Comment and name are never dropped silently for a builder frame; the builder counts them live.                                                                                                                                                                                                              |

## Design (revised after the plan critic)

- **Setting** `node_posvals`, one letter per value in send order (`P H T O F Q G C U I S D`, e.g. `PHTO`), field
  `A(char, node_posvals, [16], {0})` in `src/meshcom_settings.h`, row CFG_STR in `src/config_json.h`. Persisted on both
  platforms by the generic schema store (key 12 chars < 15; nRF52 store cap 8192 B, worst case ~4.1 KB; frozen BLE v1
  struct untouched). Empty = legacy frame (D12). `-` = builder in use, no optional values.
- **Building block** `src/pos_values.h`, Arduino-free: value table (keyword, letter, unit, format, min, max, longest
  width), keyword list <-> letter string, clamp, format one tag, and the budget check. Budget counts comment (after
  `charset_wire_field`), `#name` and `/R=` groups at their **current** length (operator text, known at save time) and
  every sensor value plus /B /A /N at its **longest**; returns which part overflows and the reason text. Every surface
  uses it; no second copy.
- **Assembler** (`buildOwnPositionPayload`, `src/loop_functions.cpp` ~5630-5960), builder path when `node_posvals` is
  set: skips `posTagSet` (so a set `--parm` no longer strips /B /A /N, D2), emits /B /A /N, the selected tags in order
  (clamped, D6; temp/onewire: pass the main and second reading unswapped plus `node_temp_swap` to `posValTag`, which applies the swap; do not call `posTempSlots` on the builder path), /R, then /Y=1 on the telemetry send path
  only (4 bytes reserved in the budget). Comment and name stay before the tags (wire order, `msg_start` :5917).
  Legacy path: byte-identical to today (no clamp; /V= removed by D7, restored by POS-VKEY-01). Dead tags `csfpegel`, `csfpegel2`, `csftemp`,
  `csfbatt` (declared, never filled) leave the list.
- **Over budget at send time** (a later comment, name or groups change, Q1): the builder frame drops the **last
  selected values** first, never the comment or name; the page shows those rows red with "over budget", `--info` names
  them. `posTextFit` stays only for legacy frames.
- **Console**: `--posvalues <keywords|none|off>` (comma list; `off` = back to legacy), refused with the reason when
  over budget; `--posvalues` alone prints list, letters and budget. `--inatx`, `--uvtag` edit the list when the builder
  is in use (add/remove `U,I` / `S`), else keep today's meaning; `--posparmkeep` is a no-op in builder mode (mandatory
  parts are always sent) and says so. Help text, info page.
- **Web** (Position page, `webPositionCard()` in `src/web_functions/web_page_setup.cpp:127`): card per mock with own
  ids (`pospool`, `posrows`, `posptime`, `possave`, `posprev`, `posstat`); the `tel*` JS helpers get an id-prefix
  parameter so both builders share one implementation. Chip data rendered server-side as `data-*` (current tag, longest
  tag, source, available). Setter posts `posvalues`, `tempswap`, `postime` (seconds; select shows stored 0 as 30 min).
  BITV: over-budget state in text as well as colour, buttons with `aria-label` naming the value, `role="status"` +
  `aria-live` on `#posstat`, fixed rows labelled "mandatory" in text.

## Waves

| Wave | Content                                                                                                                                 | Writers                        | Acceptance check (run by the orchestrator)                                                                            |
| ---- | --------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------ | --------------------------------------------------------------------------------------------------------------------- |
| 1    | `pos_values.h` + suite `test_pos_values`; setting field + config row + schema/settings goldens                                          | 1 implementer                  | worst-case vectors (each value at its longest, longest list round-trips, 103 B text case refused with the right part) |
| 2a   | Assembler builder path, /V= removal, dead tags, over-budget drop of last values                                                         | 1 implementer                  | dry-run payload for a builder list and for the legacy frame; legacy equals today's payload minus /V=                  |
| 2b   | Console `--posvalues`, aliases, help, info page                                                                                         | 1 implementer (parallel to 2a) | `--posvalues` refusal text; set, reboot, `--info` shows it persisted (host test of the store round trip)              |
| 3a   | Web server side: Position card, setter, WX page and Temperature card switch removal, interval select                                    | 1 implementer                  | page HTML carries the contract ids and data; setter refuses over budget                                               |
| 3b   | Web client: prefix-parametrised `tel*` helpers, position builder, CSS                                                                   | 1 implementer (parallel to 3a) | Chrome on DK5EN-1 (wave 4): add values until refused, reason in the status line, preview equals the node payload      |
| 4    | Docs, full gate `--stage 1,2`, Heltec build, OTA DK5EN-1, Chrome check against the mock, legacy-frame check, RAK build (DK5EN-90 on OK) | orchestrator                   | as listed                                                                                                             |

### File ownership

| Wave | Exclusive files                                                                                                                                                                                                                                                                                                                            |
| ---- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| 1    | `src/pos_values.h` (new), `test/test_pos_values/` (new), `src/meshcom_settings.h`, `src/config_json.h`, `test/golden/settings_schema_lint.py`, `test/test_config_json/`, `test/test_settings_roundtrip/`, `test/test_settings_migration/`, `test/test_esp32_settings_nvs/`, `test/test_nrf52_settings_paths/`                              |
| 2a   | `src/loop_functions.cpp`, `src/pos_ina226_tx.h`, `src/pos_tag_assemble.h`, `src/pos_text_budget.h`, `test/test_pos_tag_assemble/`, `test/test_frame_preview/`, `test/test_pos_ina226_tx/`, `test/test_pos_text_budget/`, `test/test_extudp_ack_mirror/`, `tools/tests/test_wx_web_site.py` (loop pins only)                                |
| 2b   | `src/command_functions.cpp`, `src/web_functions/web_page_info.cpp`, `test/test_command_setters/`, `test/golden/info_switch_lint.py`, `tools/tests/test_ina_web_site.py`                                                                                                                                                                    |
| 3a   | `src/web_functions/web_page_setup.cpp`, `src/web_functions/web_page_wx.cpp`, `src/web_functions/web_setup.cpp`, `src/web_functions/web_page_common.h`, `src/web_functions/web_pos_frame.h`, `test/test_web_pos_frame/`, `tools/tests/test_wx_web_site.py`, `tools/tests/test_web_setup_grid.py`                                            |
| 3b   | `src/web_functions/web/mc.js`, `src/web_functions/web/mc.css`, `test/test_telemetry_parm/`                                                                                                                                                                                                                                                 |
| orch | `platformio.ini` (registers `native_pos_values` before wave 1), generated files (`web_assets.h` before the 3a/3b tool tests, `web_request_live.cpp`, `variant-ini-effective.json`, `docs/test-suite-inventory.md`), this doc, `docs/RESUME.md`, `docs/BACKLOG.md`, `docs/rm1-commands.md`, `docs/architecture/11-wire-format.md` + `.html` |

Every writer runs `pio` only through `/private/tmp/piolock.sh` and only its own suites; whole-env runs are the gate's.

## Outward effects

- Bench: DK5EN-1 only, OTA after `identity_guard.py`, at most 2 dBm. Beacon content is checked through the dry-run
  preview on the page, not by extra transmissions. DK5EN-98 untouched.
- MC5 encoder (`tools/lora_corpus/encoders/structure.py`) keys off /V= and falls back to raw text on reordered tags:
  recorded in BACKLOG, no change in this campaign.

## Answers and findings (2026-12-13)

- Q1 accepted: a later comment, name or groups change that overflows drops the last selected values, never the text;
  rows shown red (operator: "not clean, accepted for the moment").
- Q2 accepted: a stored interval outside the five web values shows as an extra "custom (N min)" option.
- Q3 accepted: /D= becomes the selectable value `digital` (MCP23017 port bits).
- Dead tags /1= /2= /3= /4= (and /V=4): the upstream maintainer removed their fill from the position frame in
  v4.34x.05.16 (2025-05-16, commit 58af3847). The OE3 water-level station OE3XWJ-93 (Stiefern am Kamp) sends level,
  water temperature, supply voltage and GSM through the JSON telemetry channels (live on meshmap 2026-12-13), not the
  position frame. Removing the empty buffers changes no frame.
- /V= dropped (operator: "remove it and wait for somebody to shout"). meshmap code has no use of it. **Wrong premise:** the server parser reads it into `version` and the APRS-IS publish path branches on it (gate on version 4/5, telemetry layout per version); D7 reversed by POS-VKEY-01. The meshmap production logs
  carry no raw position frames, so production use could not be checked from logs.
- Telemetry today: a set `--parm` makes `posTagSet` return NONE, so the position frame loses /B /A /N and every sensor
  tag (`--posparmkeep` keeps /B /A /N only). D14 (operator OK 2026-12-13): the builder frame ignores `--parm`;
  the admin picks the values, and chips whose value already goes out in telemetry carry the hint "also in telemetry".

## D15 (operator OK 2026-12-13): both builders on one page

- The Telemetry card moves from the WX page to the Position page, directly below "Position frame and Sensor Data".
- Live interplay in the browser, before any save: a value in the telemetry rows marks the same value in the position
  builder "also in telemetry" (chip and row); telemetry off (no rows / `--parm none`) clears the marks.
- Legacy node (builder never saved) with telemetry on: the position card shows today's stripped frame, rows "not sent:
  telemetry is on", and the line "Save this frame to choose its values yourself".
- No automatic removal in either direction; each builder keeps its own budget, interval and Save.
- Ownership: 3a also takes `src/web_functions/web_functions.cpp` (Position page) and the telemetry pins in
  `tools/tests/test_wx_web_site.py`; 3b adds the cross-builder update to the shared JS.

## Wave 1 notes

- Clamp ranges in `src/pos_values.h` (same widths as D6): press 300..1100, hum 0..100, temp/onewire -55..125, baroalt
  -500..9999, qnh 850..1100, gasres 0..9999.9, co2 0..8192, vbus 0..36, vcurrent -3200..3200, uvindex 0..15. The web
  shows these longest tags.
- Advisor round 1: REWORK (presence gate `posValPresent`, import validation of `node_posvals` in `src/config_json.cpp`,
  bounded letter scan, temperature swap contract, tests against today's helpers, naming). Fresh Sonnet-high rework.
- For the 2a brief: the builder tag buffer must hold POS_TEXT_BUDGET+1 bytes (today `strconcat[100]` caps tags at 99).
  When comment + name + groups + mandatory alone exceed the budget (reachable: 25 + 20 + 39 + 19 = 103; only after a
  later text change, saving refuses it), the builder frame sends no optional values and falls back to today's
  `posTextFit` (comment first) as the last resort, with the drop marker. A stored `node_posvals` that fails
  `posValsLettersValid` reads as "" (legacy).

## Wave 2 notes

- Advisor round 1: REWORK (2 must-fix in the console: `--info` must name left-out values and a phone position
  must not reset that record; help text for `none`). Fresh Sonnet-high rework with the should-fix items (shared
  `posValsInUse`, sensor-gate pins, pure `posValsEdit`, dead assertion, /V= comment).
- Decided (orchestrator): /Y=1 is only sent by the manual `--sendtele`; no 4-byte reservation in the budget. A
  `--sendtele` frame that overflows drops the last selected value like any other overflow.
- Board compile before rework: Heltec flash 55.3 %, RAK flash 89.2 % (+0.6).

## Wave 3 notes

- 3a (server: card markup, `posframe` setter, Telemetry card moved to the Position page, swap switches gone) and 3b
  (client: POSB-JS block, CSS) ran in parallel against a written markup contract (`#poscard` data-\*, `#pospool`
  chips, `#posrows`, `#posptime`, `#possave`, `#posstat`; save `setvalue('posframe','KW|TSWAP|POSTIME')`).
- Advisor round 1: REWORK, 3 must-fix (classic frame with telemetry not counted, groups length missing without a
  position, classic list not derived from the dry frame) + 9 should-fix. Fresh Sonnet-high rework: pure
  `webPosFrameApply` and `webPosClassicLetters` (web_pos_frame.h, host vectors), `data-grc`, altitude in metres,
  real absent reasons, live preview with unsaved changes, node test `tools/tests/test_webgui_posbuilder.mjs`.
- Orchestrator: a stored value whose sensor is not built keeps its chip so the browser counts it.
- Advisor round 2: 1 must-fix (node refusal wiped from `#posstat` after the reload), 2 should-fix (JS vs C++
  budget vectors, custom interval label); done by the orchestrator with a fail-before node test.
- Gate fallout fixed: the POSB CSS sat after `.rmrow{` and leaked into the Remote page CSS test (moved above it);
  the extudp pin for the removed inatx switch now pins its absence.
- Open for wave 4: the browser check against the mock; the preview of a classic frame with telemetry cannot show
  /B /A /N values (the caption says they come with the save).

## Status

| Wave  | State                                                                                                                            |
| ----- | -------------------------------------------------------------------------------------------------------------------------------- |
| 1     | done: advisor REWORK (2 must-fix) then APPROVED; gate `--changed` PASS (176 envs, 5283 cases, 6 boards link); mutation check red |
| 2a    | done: builder path, /V= and dead buffers removed; advisor REWORK (2 must-fix, console) then APPROVED                             |
| 2b    | done: --posvalues, aliases, help, --info, info page; gate --changed 177 envs 5299 cases, 6 boards link                           |
| 3a-3b | done: advisor REWORK twice then fixed; gate --changed PASS (66 steps, 802 cases)                                                 |
| 4     | docs done; open: full gate, RAK build, DK5EN-90 flash on operator OK (DK5EN-1 OTA and Chrome check done)                         |
