# E1 Structure and maintainability: DRY, size, testability, control flow, global state

Source: `/tmp/audit-research/w2/E1-structure-dry.rows.md` (450 primary, 252 secondary), notes-all.md, checklist
§17.4, §17.6, §25.2, §26.5, §1.5, H6, M5, M6. Row ids are copied from the rows; figures are the project's own
(census-structure, architecture/04, tools/arch_*.py) and are heuristic where the row says so.

## Part 1: Patterns

### E1-01 Per-platform twin implementations drift (ESP32 copy vs nRF52 copy)
- Home: §17.6 Duplicate and Divergent Implementations
- Status: extends (17.6 names two twins; it lacks the twin inventory, the drift-matrix procedure, "fix lands on one platform only is the most frequent defect shape", and the per-platform main loops)
- Rows: 72 | Yield: high
- Evidence:
  - DRY-21 / DRY-22: nRF52 UDP-RX and `checkSerialCommand` missed ACK level 0x02 and the NUL-byte guard
  - D1-01a..h: eight further drifts in one UDP handler pair (odd-size zero-scan read, RX-01 guard, NOPOS, CONF zero-address)
  - UDP-D1..D4 / ac4a7638: nRF gateways never showed server DMs; frozen nRF copy crashed on a 3-byte "GAT" datagram
  - P3/P5, up#1280 1.1, PONG-RX-01: nRF52 ping loop had no budget, no stop, pinged forever
  - DR-TIMERS: BattTimeWait 500 ms on ESP32 vs 30000 ms on nRF52 (60x), INA226 15 s vs 60 s
  - b426a5c1-UK: UK coding rate 4/5 on nRF52, 4/6 on ESP32 (index scale differs per platform)
- Draft:
  - **Per-platform twins drift; a fix lands on one side only:** the same feature exists once for ESP32 and once for nRF52 (UDP handlers, serial command parser, ping loop, battery, GPS setup, main-loop scheduler, country tables, gateway service) and the copies diverge in guards, units and ordering (DRY-21, DRY-22, D1-01a..h, UDP-D1..D4, P3/P5, DR-TIMERS, b426a5c1-UK, up#778 missing `else`, RX-01 guard ESP32-only). Divergence ranges from a missing NUL guard that hangs the parser (DRY-22) to a negative `memcpy` length that crashes only the nRF copy (ac4a7638). Measured twin similarity is low (nrf52_main vs esp32_main 0.26, udp_functions vs nrf_eth 0.22, flash files 0.06), so the twins already differ beyond a mechanical merge; the census counts ESP32/nRF52 pair drift as 19 instances (C06, CQ-10). *Check:* (1) list every function that exists in both `esp32/` and `nrf52/` (and `udp_functions.cpp` vs `nrf52/nrf_eth.cpp`, `checkSerialCommand`, `read_batt` vs `batt_function_old`, `sendMeshComUDP` vs `sendUDP`); (2) for each diff in a PR, ask the question on the other side ("does the twin have this guard, this unit, this clamp, this `else`?"); (3) every line that exists on one platform only must carry a stated reason; (4) when unifying, give each difference an operator verdict (esp32-correct, nrf52-correct, both-wrong, both-valid) before merging, default winner none.
  - **Same name, different meaning:** a marker, counter, constant column or probe value shared between platforms with different units or semantics gives fleet statistics that compare unlike quantities (doTX markers CAD_FREE/TX_START, up#1157 6; shared `track_freq` column, MHz on ESP32 vs Hz on nRF52, up#1207 RF-09; UK coding-rate index 1 vs 2). *Check:* for every shared table column or log marker, state the unit and the point in the flow on each platform; split columns whose unit differs.
- Grep: `diff <(sed 's/nrf52/X/g' src/nrf52/FILE) <(sed 's/esp32/X/g' src/esp32/FILE)`  (twin diff per pair)
  `python3 test/golden/twin_diff.py --check`  (project tool: compares current dumps against committed before-diff)
- Flags/tools: `tools/arch_duplication.py` (token-normalised 12-line windows, ranking signal); `nm` symbol check that both platform builds export the same API (C06 fix list).

### E1-02 Per-board clone families: "new board arrived, copy the closest board's files"
- Home: §17.6 Duplicate and Divergent Implementations
- Status: extends (17.6 has no board/variant clones)
- Rows: 21 | Yield: medium
- Evidence:
  - DUPLICATION-PATTERN: 393 duplicated 12-line windows; t5-epaper from t-deck-pro, nRF52 tree from ESP32 tree
  - neo-93/94: T5 `peri_gps.cpp` a stale fork, 14 references to nonexistent `bGPSDEBUG_DETAIL`, duplicate `gps` definition; wrong PCAS03 checksum in the maintained twin
  - neo-W7-1: RF_FREQUENCY copied 28x and LORA_SF 31x across variant `configuration.h`
  - neo-92: twenty 713-line `lv_conf.h` copies for boards that do not use LVGL
  - GPIO-09: eight T-Deck pin copies inherited into the T-Deck Pro variant
  - BLD-03 / R4-01: env never compiled; one of five `lv_conf.h` copies lacked `LV_MEM_CUSTOM 1`, a 48 kB array pinned in DRAM
- Draft:
  - **Board clone families keep stale values and miss fixes:** driver glue and variant configs are created by copying the nearest board (`peri_gps`, `peri_lora`, `power_controls`, `lv_conf.h`, `configuration.h`, variant `platformio.ini`), so a fix in one copy never reaches the others and a stale copy keeps values the clone should not have (ADC_MULTIPLIER on a Heltec clone, 0.00 V battery; GPIO-09 pins; R4-01 LVGL arena; neo-W7-3 `upload_command` repeated in 23 variants; B-06 `lib_deps` versions drifting). Measured: T-Deck Pro vs T5 `peri_gps.cpp` 292/317 lines, diff 145; screen manager about 90 % identical; variant configs 30 files / 3,397 lines, E22 cluster 0.92 to 0.98 similar. A copied env that is excluded from every sweep as "known broken" is edited unchecked (BLD-03, eight blockers). *Check:* run a similarity scan over per-board directories (`tools/arch_duplication.py`, 12-line window, ignore windows with fewer than 6 unique lines); for each pair above about 0.85 similarity decide: shared module with a board define, or documented fork with a reason. Move shared defaults into one `configuration_default.h` with `#ifndef` guards and `extends=` bases, and prove the preprocessor-effective values equal the old ones. Build every env at least compile-only in CI so a clone cannot rot (BLD-03).
  - **Do not merge blindly:** a per-board merge can touch vendored code and mutually exclusive files with zero binary benefit (F4-5, plan dropped). *Check:* measure the binary and maintenance benefit before the merge (see E1-09).
- Grep: `grep -rnE '^#define (RF_FREQUENCY|LORA_SF)' variants`  (per-variant copies of a shared default)
  `find variants src -name lv_conf.h`  (then check which one is on the include path with `#pragma message`)
- Flags/tools: `tools/arch_duplication.py`; a golden of preprocessor-effective macros per env (neo-W7-1 test).

### E1-03 One predicate, rule or helper hand-copied N times
- Home: §17.6 Duplicate and Divergent Implementations
- Status: extends (17.6 lists ALT-34 and the formatter/parser cases; this adds the quantified copy census and the board-list predicate)
- Rows: 88 | Yield: high
- Evidence:
  - P12: "ping is active" copied five times in three variants; one variant caused P1 (HEY silenced forever)
  - DRY-25: I2C bus-reset board list in nine places in four files; bmx280 omitted BOARD_E22_S3 (bus hang)
  - GRD-01: "board drives a U8g2 OLED" written in six places; one omitted BOARD_T5_EPAPER
  - 28eb83bf / FORMAL-02 step 1: eight to nine hand-rolled hex decoders, two URL decoders, three percent decoders
  - DRY-23 / D3-02: msg_id composition pasted 9+ times, ring-enqueue triple 16 times, seven identical send epilogues
  - R1-02: two phone-framing switches differed in one arm for years (`blelen-1` dropped the last character)
  - BOOT-01: "MeshCom 4.0" hard-coded in nine places while the firmware is 4.40
  - RM-hmac / DRY-R07/R08: HMAC-SHA256 three times, SHA-256 twice in one image
- Draft:
  - **Hand-copied predicate, helper or constant:** a rule that must be identical is typed N times and the copies disagree on one case (ping-active predicate x5 in 3 variants, P12; "node unconfigured" in 5 places, ALT-34; callsign upper-casing x3, two silently truncating, CR-05; position setter x3, only RM range-checked lat/lon, DRY-01; set-clock block with thresholds 2023 vs 2020, DRY-R06; temp offset applied in 4 drivers but not AHT20/SHT21/SHTC3, up#1200; hex decoder x8; RNG fill x4, WEB-rng; reply canonical string built separately by signer and verifier, DRY-06). *Check:* for every predicate, parser, formatter, hash or constant in the project, grep for the 2 to 3 most characteristic tokens and count sites; two or more hits with different spellings is a finding. Replace by one function or macro in an Arduino-free header with an exhaustive or differential test against the old copies (hex decoder: all 256 values against frozen copies).
  - **Board lists as predicates:** `defined(BOARD_A) || defined(BOARD_B)` retyped per site, or its negation `!A && !B`, grows with every new board and silently omits one (GRD-01 six to eight sites, three spellings; DRY-25 nine places and `(BOARD_E22_S3)` without `defined()`; ALT-32 11-term negative chain retyped 6 times; census-A6 `rtc_functions.cpp` still copies the list 4 times after the fix). *Check:* count `defined\(BOARD_` per file; every repeated list becomes one capability macro (`MC_HAS_U8G2`, `MC_I2C_NEEDS_BUS_RESET`) defined once in `configuration_global.h`, and a grep for the raw list must return only that definition.
  - **Copied epilogue or emit sequence:** the same send/persist/format tail pasted at 8 sites (D3-02), the same radio-TX critical section 3 times with differing rollback (D3-06), 4 EXTUDP send sites (5d56dcba) means one site gets a later fix. *Check:* find 3+ copies of a 10 to 25 line window (`tools/arch_duplication.py`) and read them side by side for the divergent line.
- Grep: `grep -rnE 'defined\(BOARD_[A-Z0-9_]+\)' src | awk -F: '{print $1}' | sort | uniq -c | sort -rn`  (board-list density per file)
  `grep -rnE '\(BOARD_[A-Z0-9_]+\)' src`  (board name in parentheses without `defined()`)
  `grep -rnE '0x3FF\)|<<10\)\|' src`  (msg_id composition; adapt to the project macro)
- Flags/tools: `tools/arch_duplication.py`; `-Wundef`.

### E1-04 Copy-paste slip: the pasted block keeps the old identifier, flag or handler
- Home: §17.6 Duplicate and Divergent Implementations
- Status: extends (17.6 covers divergence of copies, not the slip inside one pasted block)
- Rows: 11 | Yield: high
- Evidence:
  - N-34: seven of eight NaN guards compare `cpress` instead of their own buffer, so `/H=nan` goes on air
  - WEB-TEMPOFF-01: getter branch tests `tempoffsetindoor` twice, `tempoffsetoutdoor` always 422
  - WEB-04 (sendpos): web handler issues `--nomsgall` after a copy of the block above
  - D2-03: `--specstep` writes `node_specsamples` and `--specsamples` writes `node_specstep`
  - TD-31: `setup_name` and `setup_comment` blocks pad `setup_callsign`
  - C16-LITERAL: getparam searched "/setparam/?"; zoom-out called `sdmap_zoom_in()`
  - WEB-DUP-01 / up#1281: two HTML elements with `id="extudp"`
- Draft:
  - **Pasted block, wrong target:** a block is copied and only part of it is renamed, so one condition tests the sibling's variable, one setter writes the sibling's member, one handler toggles the sibling's flag, or two DOM elements share an id (N-34 x7 of 8, WEB-TEMPOFF-01, D2-03, TD-31, WEB-04, C16-LITERAL, WEB-DUP-01). The compiler is silent because both identifiers are valid. *Check:* for every run of 3+ near-identical blocks (guards, getter/setter branches, `if (x.equals("a")) ... else if (x.equals("a"))`), read them as a table and confirm each row uses only its own identifiers; write a test that exercises every row individually (round-trip each setter/getter pair, each key reaches its own member). After fixing one, grep the same shape for siblings (the second `--setowndns`, the sibling `--specsamples`).
- Grep: `grep -nE 'equals\("[a-z]+"\)' src/web_functions/web_setup.cpp | sort -k2 | uniq -d -f1`  (duplicate branch keys)
  `grep -rnoE 'id="[a-z0-9_]+"' src/web_functions | sort | uniq -d`  (duplicate DOM ids)
- Flags/tools: gcc `-Wduplicated-cond -Wduplicated-branches -Wlogical-op` (not enabled in the project today, census-B2/B4); cppcheck `duplicateCondition`, `duplicateBranch`.

### E1-05 Producer and consumer of one contract are written separately and drift (encoder/decoder, C++/JS/Python, web/console/BLE, signer/verifier)
- Home: §17.6 Duplicate and Divergent Implementations
- Status: extends (17.6 has GET/PUT escaper and the two JSON scanners; this adds layer pairs, command producers vs parser rungs, tool re-implementations of firmware rules)
- Rows: 34 | Yield: high
- Evidence:
  - APRS-02 / N-32: firmware emits 17 `/X=` keys, its own decoder knows 14; MCProxy 10; app 13
  - web volt toggle (rca-1, producer-match-lint): web sent bare `--volt` for 2.5 months after the rung became `volt on|off`
  - c3432031 / DRY-02..04,07: RM command lists duplicated in allowlist, toggles, dispatch tables and page JS
  - BLE-VS-TEXT-CMDS: binary opcode path writes settings directly and skips `checkRegexCall()`
  - 9b96d884: web `setvia` compares raw field, `--via` stores trimmed upper-case: valid input reported FAIL
  - DRY-06: signer and verifier each build the reply canonical string separately
  - up#1316 / SENS-02: server and SENS claim sets differ (BMP3 writes t, `sens` does not claim it)
- Draft:
  - **Two ends of one contract, no shared source:** an encoder and its decoder, a C++ validator and its JavaScript copy, a GUI control and the parser rung it feeds, a signer and its verifier, a settings write path and the console gate are written separately and drift (APRS-02: 17 emitted keys vs 14 decoded; N-32; RM allowlist x5 and JS/C++ error strings, DRY-02..07; DRY-06; web volt producer vs rung; BLE binary 0x50/0x55 vs `--setcall`; LoRa `{SET}`, config import, nRF52 BLE blob and web spectrum page bypassing `commandAction()`, rest-2; tools such as `loganalyse.sh` and `nbrlog.py` re-implementing firmware rules). *Check:* for every contract list the producers and consumers (firmware encoder, decoder, MCProxy, app, web page, console, BLE, RM, scripts) and make one of them normative: a single X-macro or table feeds the rest, or a lint proves the pair agrees (`producer_match_lint.py`: every internally produced command string hits a rung compiled on every board where the producer exists; `info_switch_lint.py`: every setup-page switch appears on the info page). Add a round-trip test (decode(encode(x)) == x over every key) and a test per surface.
  - **Second door around the validator:** settings may be written through console, BLE, web, RM, LoRa and JSON import; each path needs the same gate, and a path that skips it (BLE accepted lat 95 where serial rejected it, DRY-01; `--setpress` bypassing the BME680 latch, gps-F7) is the bug. *Check:* grep every writer of a setting member, not only the command rung; one regression test per surface.
- Grep: `grep -rnE 'meshcom_settings\.[a-z_]+ *=[^=]' src | grep -v command_functions`  (writers that bypass `commandAction()`)
- Flags/tools: project lints `test/golden/producer_match_lint.py`, `info_switch_lint.py`, `settings_persist_lint.py`; a normative table (`11-wire-format.md` section 1.8).

### E1-06 A hook, guard or feature added to one of two parallel ingress/egress paths
- Home: §17.6 Duplicate and Divergent Implementations
- Status: extends (M3 covers task context of one handler; this covers the same function missing from the sibling path)
- Rows: 12 | Yield: high
- Evidence:
  - DM4-F1: `:sto` notice parsed only on LoRa ingress; gateway and Ethernet paths show it as plain DM text
  - SNF-GW-01: store/ack decision for foreign DMs duplicated in OnRxDone and both GATE handlers
  - GW-GROUP-01: UDP path accepts every numeric group (`CheckGroup`), LoRa only own groups (`CheckOwnGroup`)
  - up#1257 1.3: GATE handlers check path for own callsign, the LoRa path did not
  - #1314 msgwake: shared wake gate, then sibling OLED, e-paper, Wireless Paper and T-Deck wake sites each needed their own gate
  - up#1244: `sendMessage()` echoed to the phone ring only if `hasMsgFromPhone`, EXTUDP origin never set it
  - S&F wave 4 / stage 4: `msgstoreLoop()` missing in the EXTERNAL_RADIO tick; `stoHolderClear()` missing on two twin paths
- Draft:
  - **Hook wired into one of two parallel paths:** the same inbound or outbound message can enter by LoRa, UDP/server, Ethernet, EXTUDP, BLE, KISS; a new rule (group filter, own-callsign check, store hook, ACK attribution, wake gate) is added to the path the author tested and not to its siblings (DM4-F1, GW-GROUP-01, up#1257 1.3, up#1244, #1314 msgwake, S&F wave 4, BULK-A3a-udpgrp "UDP gateway path has no group filter at all"). *Check:* for any new gate or hook, enumerate all ingress points (grep the sink function: `sendDisplayText`, `addTxRingEntry`, `addLoraRxBuffer`, `dmOutboxOnAck`) and all display/wake sites; prove each is covered, or move the rule into the single shared function (`gw_phone_route.h`, `msgstore_hook.h`) so the call sites cannot drift. Add one test per ingress with the same input.
- Grep: `grep -rn 'sendDisplayText\|addLoraRxBuffer\|dmOutboxOnAck' src | awk -F: '{print $1}' | sort | uniq -c`  (callers of one sink: each ingress file must appear)
- Flags/tools: twin tests (E1-29); `test_udp_frame_twin`.

### E1-07 The name or location lies: `*_old` is live, both `#if` arms ship, a dead twin sits where the live one should be
- Home: §17.6 Duplicate and Divergent Implementations (M5)
- Status: extends (M5 covers the battery pair; new evidence on file names, include paths and "RESOLVED" labels)
- Rows: 11 | Yield: high
- Evidence:
  - DRY-20 / D1-08: `batt_functions.cpp` on 12 to 13 variants and `batt_function_old.cpp` on 15 to 17; a fix in one misses half the fleet
  - census `batt_function_old.cpp`: 1017 lines, LIVE for Heltec V2/V3/V4, T114, T-Echo, RAK, T-Deck Pro; diff between the two files 1620 lines
  - BAT-04-dup: both files define `global_batt_charge`; different boards build different files
  - D1-08: 48 of 51 lines of the battery-detect state machine identical; fix landed in the TU the reporting board does not link
  - CQ-04 / 478: two `lv_conf.h`; the one beside the sources is never on the include path (the active one is `variants/t_deck_plus/`)
  - DRY-20 relabel: audit status RESOLVED meant "finders agreed", not "fixed"
- Draft:
  - **Misleading name or location of a live copy:** `batt_function_old.cpp` is compiled for most boards, `batt_functions.cpp` for the "new" ones; a file named `_old`, `_legacy`, `.orig`, or sitting beside the sources can be the one that ships, and a config file beside the sources can be the one that is dead (`src/t-deck/lv_conf.h`, CQ-04, two reviews and a research brief were misled; verified via `#pragma message`). *Check:* before calling a file dead or a copy the master, enumerate the build targets for each arm: `grep -n 'build_src_filter\|USE_NEW_BATT' platformio.ini variants/*/platformio.ini`, count variants per arm, and confirm with a compile-time probe (`#pragma message`) or `nm`; record the counts (12/15 became 13/17 as variants were added). A fix to a duplicated subsystem names both files. An audit label such as RESOLVED must mean "fixed in the tree", and the commit cites the finding id.
  - **Remedy:** extract the shared logic into one header both files include (`batt_pipeline.h`, `batt_detect.h`) and delete the copies one by one; until then pin both with a twin test (`test_batt_pipeline`: Brown-block formula against a verbatim copy of the old formula).
- Grep: `grep -n 'USE_NEW_BATT' variants/*/platformio.ini variants/*/configuration.h | wc -l`
  `find src variants -name 'lv_conf.h'`
- Flags/tools: `#pragma message("ACTIVE: file.cpp")` probe; per-env `pio run -t size` symbol listing.

### E1-08 Selection logic duplicated as else-if chains instead of one data table
- Home: §17.6 Duplicate and Divergent Implementations
- Status: extends (17.6 has ALT-34 sentinels; this adds the table-instead-of-chain remedy with a golden)
- Rows: 11 | Yield: medium
- Evidence:
  - cf66ad18 / GW-SERVERS-01: three server-selection chains (ESP32, nRF52 dynamic, nRF52 static) drifted; static nRF52 lacked HC and HB
  - up#1213: Hamnet NTP chosen by second IP octet; `44` term had no effect; `--srvip` ignored on the static path
  - 8d232bde: nRF52 lost DL, HC pointed at a Hamnet-only address on the Internet branch
  - K-22: "server choice is a table not a chain"; 16 Unity cases per cell, 700-row old-vs-new matrix
  - D3-05: 14-case country switch duplicated per `#if BOARD_RAK4630`; data in code
  - CTY-01: `startFIXUDP()` special-cases IT, DHCP `startUDP()` has none
- Draft:
  - **Chain of `if/else` that is really a table:** server, country and RF-profile selection written as else-if chains per platform and per network mode drifts (cf66ad18 three chains; CTY-01; D3-05 14 cases x 16 lines duplicated per board branch; RF-09 shared column with two units). *Check:* if the same decision (country to RF profile, network to server and NTP) appears in more than one place, replace by one `const` table plus one resolver, assert every cell with a literal test (a changed IP or host fails), and prove the replacement equal to the old code with a golden produced by executing the old code (700-row grid for GW_SERVERS). Rows whose unit differs by platform get separate columns.
- Grep: `grep -rn 'srv_path\|node_hamnet_only' src | awk -F: '{print $1}' | sort | uniq -c`  (selection scattered over files)
- Flags/tools: golden-grid test generated from the legacy code; lint test on the table (`test_gwsrv_select`).

### E1-09 Duplication-audit method: measure before merging, enumerate arms, grep siblings, diff the twin
- Home: §17.6 Duplicate and Divergent Implementations (new "Method" bullets)
- Status: extends
- Rows: 12 | Yield: high
- Evidence:
  - F1 doc fact-check (notes): "sum of function lengths as duplication" was used as an overlap figure
  - TOOL-DUP: `arch_duplication.py` 12-line window, windows with fewer than 6 unique lines skipped; 393 windows, "ranking signal only"
  - C-14: extraction cost estimate corrected from 5 to 8 sessions down to 1 to 2 (closure of 7 globals + 3 stubs)
  - F4-5: merge of per-board `power_controls.cpp` would touch vendored code, zero binary benefit, plan dropped
  - R1-siblings / H-16 / C-16: after "make X safe" a sibling stays unfixed; a 25-line copy leaves out the branches missed later (PR #1219: bGateway_done, EXTUDP, KISS)
  - ow-feature-slicing-dup: waves cut by feature rebuilt four copies of a biquad and four AGCs
  - REWRITE-NO: 1:1 rewrite rejected, old code is the reference for field interop; strangler phases
- Draft:
  - **Measure before recommending a merge:** every headline number in a duplication plan is re-derived with the stated command before it drives work. The F1 fact-check found a "duplicated" figure that was a sum of function lengths, not an overlap; line counts from `grep -c` counted lines, not arms; two data points were generalised to "every release". Use token-normalised windows (project tool `tools/arch_duplication.py`: 12-line window, skip windows with fewer than 6 unique lines; 393 windows repo-wide; the report is a ranking signal, not a verdict) and a pairwise similarity (0.26 for the main loops, 0.22 for UDP, 0.06 for flash) that decides between "merge mechanically" and "carve out function by function with a twin test". A merge that touches vendored or mutually exclusive code, or has no binary or maintenance gain, is dropped (F4-5).
  - **Before treating an `#if` twin as dead:** enumerate the build targets per arm (E1-07); a non-compiled file can still be live on a flagship board.
  - **After a fix, grep for siblings of the same shape** (R1-siblings, M4): the same predicate under another name, the same twin on the other platform, the same slip in the next paste; a partial fix reads as done. A function that "copies 25 lines of another" is a finding (H-16): call the helper.
  - **Slice shared building blocks first** when work is cut into waves, so later waves reuse one module (ow-feature-slicing-dup); keep a rewrite out unless a spec and harness exist (REWRITE-NO: 218 command arms with hand-computed offsets, wire format only in the decoder).
- Grep: `python3 tools/arch_duplication.py`  (project tool, default window 12)
  `python3 tools/arch_metrics.py`  (per-function LOC, CC, NEST, PP; no pass/fail threshold)
- Flags/tools: `tools/arch_duplication.py`, `tools/arch_metrics.py`, jscpd/PMD CPD as alternatives.

### E1-10 Oversized source files and compiled-tree litter
- Home: NEW SECTION "Structural Health: Size, Control Flow, Dead Code" (place after §26)
- Status: new
- Rows: 13 | Yield: medium
- Evidence:
  - census (25 largest files): `command_functions.cpp` 9654, `loop_functions.cpp` 7336, `esp32_main.cpp` 6377 lines; the top 3 hold 23.4k lines (9 % of src)
  - COMMANDFILE-SIZE: command_functions 6,331 lines at the 2026-07 audit, "the constant upstream merge-conflict hotspot"
  - WEB-SPLIT, 5cceb18a, 55f2d728, 8025a723, 9fbbfccc, 3657932e: `web_functions.cpp` split in six commits without behaviour change
  - INS-03: `MC_INJECT_HOOKS` defaults to 1, about 430 lines of injection machinery in every shipped image
  - C-07 / F1-5: LVGL table code lives in `mheard_functions.cpp` (layering violation; direction of the violation was first documented backwards)
- Draft:
  - **File size and seams:** rank files by lines and by churn; the project's census lists `command_functions.cpp` 9654, `loop_functions.cpp` 7336, `esp32_main.cpp` 6377, `lv_obj_functions.cpp` 5454, `web_functions.cpp` 4891, `lora_functions.cpp` 4269 lines; 3 files hold 9 % of `src`. Large files are not the defect; the defect is a file that mixes layers (display rendering, ring management, beaconing, telemetry, string utilities and about 200 file-scope globals in `loop_functions.cpp`, SIMP-27) or that is compiled in no test environment (E1-26). *Check:* `xargs wc -l < filelist | sort -rn`; for each file over the project's own working bar (no stated threshold: 1000 lines is a reasonable review trigger) list the responsibilities, find a seam (the web split moved config export, mailbox actions, AU status JSON, pin tables and W5100S glue into their own units verbatim), extract mechanically, and prove byte-identical behaviour. Debug machinery defaulting on (`MC_INJECT_HOOKS`) and `.orig` or report files in the compiled tree (SIMP-29) are flagged separately.
  - **Layering:** UI code inside a data module (LVGL table in `mheard_functions.cpp`) or logic inside a UI file (neighbour-table logic in `ui_deckpro.cpp`, D4-03) means the UI cannot be tested and the logic is cloned. *Check:* grep includes of UI headers in data modules.
- Grep: `find src -name '*.cpp' -o -name '*.h' | grep -v '/Fonts/' | xargs wc -l | sort -rn | head -25`
  `grep -ln 'lvgl\|lv_obj' src/*.cpp`  (UI includes in non-UI modules)
- Flags/tools: `tools/arch_metrics.py`; `wc -l`; per-file churn from `git log --numstat`.

### E1-11 Oversized functions, high complexity and deep nesting
- Home: NEW SECTION "Structural Health: Size, Control Flow, Dead Code"
- Status: new
- Rows: 16 | Yield: high
- Evidence:
  - census (heuristic, column-0 to next column-0 `}`): `commandAction` 8259 lines, `esp32loop` 2343, `OnRxDone` 1933, `nrf52loop` 1650, `esp32setup` 1338
  - architecture/04: `OnRxDone` 968 LOC, CC 126, NEST 13 (deepest in tree); `esp32loop` 1,947 LOC, CC 263, NEST 9; `nrf52loop` CC 185
  - FUNCSIZE-DIST: 1,032 functions; over 100 LOC 81 (7.8 %), over 200 LOC 36, over 400 LOC 11, over 800 LOC 6: "the problem is six functions"
  - SETDISPLAYLAYOUT: 1,181 LOC but CC 4 (generated-code-shaped LVGL construction): length alone is not the signal
  - ESP32SETUP / PREPROC-DENSITY: 1,129 LOC with 107 preprocessor branches; `esp32_main.cpp` 404 `#if` lines; the shipped function differs on each of 29 ESP32 envs
  - CMD-STACK: `commandAction()` frame holds two 300-byte buffers plus a `String` for the whole dispatch
- Draft:
  - **Function size, complexity, nesting, preprocessor density:** measure per function lines of code, a decision count (CC = if, for, while, case, catch, `&&`, `||`, `?` plus 1), maximum brace depth (NEST) and number of preprocessor branches (PP). The project's own tool is `tools/arch_metrics.py` (buckets over 100, 200, 400, 800 LOC; it ranks and has no pass/fail threshold; the brace scan misfires on `#ifdef`-guarded else-if). Measured: 81 of 1,032 functions exceed 100 LOC, 6 exceed 800; the worst offenders combine size, complexity and consequence: `OnRxDone` (CC 126, NEST 13, dedup, decode, mheard, routing, display, BLE and UDP enqueue inline in the radio callback, only 12 of 423 globals atomic), `esp32loop` (CC 263, a flat series of `millis()-x_timer>=interval` blocks), `commandAction` (E1-12). Rank by LOC x CC x NEST, not by length alone (`setDisplayLayout` is long and flat, no action). *Check:* run the metrics tool, take the top 10 by LOC x CC x NEST, and for each ask what the test seam would be; flag nesting deeper than about 6 (census: depth 13 at `lora_functions.cpp:2415`, 10 at `web_functions.cpp:3682`, 9 at `esp32_main.cpp:4211`); a function with more than one `#if` per ten lines is a different program on each env and needs a board descriptor or capability macros, and each env must be built after touching guarded code.
  - **Frame cost:** large locals in a long-lived dispatcher (600 B in `commandAction`, 700 B compat struct) are stack held for the whole call; on the 4 KB nRF52 loop stack that matters (see the memory sections). *Check:* `-fstack-usage` for the top functions.
  - **Long `else-if` runs are not the problem in this tree:** the longest true `else if` run is 10; the problem is the flat `if` ladder (E1-12), so measure sibling `if` rungs, not `else if` length.
- Grep: `python3 tools/arch_metrics.py`
  `grep -c '^#\s*if' src/esp32/esp32_main.cpp`  (preprocessor density; row: 404 lines)
- Flags/tools: `tools/arch_metrics.py`; `lizard`; `-fstack-usage`; gcc `-Wframe-larger-than=`.

### E1-12 Order-dependent prefix command ladder: a shorter prefix shadows a longer command
- Home: §26.5 Sequential-Prefix Command Dispatch (Shadowing)
- Status: extends (26.5 says "check the order" and "use a table"; MeshCom now has measured shadow cases, the exact-token fix, and a lint recipe)
- Rows: 18 | Yield: high
- Evidence:
  - D2-10 / D2-02: `commandCheck` prefix compare; 13 order-dependent pairs; `--softser app0` swallowed by `--softser app`, `iNextTelemetry` never reset
  - census-structure: 361 sibling `if(` rungs at one indent level in an 8259-line function plus 375 `commandCheck`-style tests file-wide
  - up#1288 / up#1316: status rung `commandCheck("aprswx")` also matched `aprswx on/off`, the app got no settings
  - W3-MSGID-ORDER: `commandCheck()` truncates to the command word, so `--msgid` after `--msg` would execute `--msg`
  - NET-04 / D2-01: two `--setowndns` handlers, the second unreachable, its offset +11 vs +12
  - WEB-D4: router uses `indexOf` over the whole header window, so a Referer or query value containing a route token reaches the wrong handler
  - F1-7: doc's cited `--setinfo` shadowing hazard does not exist; the verified cases are `softser app0` and `setowndns`
- Draft:
  - **Order-dependent prefix dispatch:** a ladder of `if (commandCheck("x"))` blocks matched by prefix, in source order, makes every ordering a hidden contract: `--softser app` hides `--softser app0` (D2-02), a status rung hides `aprswx on/off` (up#1288), a command placed after its prefix never runs (W3-MSGID-ORDER), a duplicate handler is dead (NET-04), and a web router with `indexOf` matches route tokens inside Referer and query (WEB-D4). Measured: 361 sibling `if(` rungs in one 8259-line function, 13 order-dependent pairs; only exact-token matching (`commandMatches`: whole word, space/CR/LF terminate) removed the prefix class, and `--posx`, `--infox`, `--msgidx` were then rejected. *Check:* for every pair (A, B) where A is a prefix of B or A matches B's text, confirm B is tested first or the match is exact-token; test that each command form reaches its own handler (including the `on|off` and `0|1` variants and the bare form); run `test/golden/command_ladder_lint.py` and `command_name_scan.py`; for a new `--x on` row, check it against every earlier `--x` line. Prefer a table `{name, handler, flags}` with exact-match keys; where the ladder stays, pin the order with source-text tests (rung with arguments above plain rung, no rung after an opening `#if`).
  - **Web and BLE routers have the same hazard:** match on the parsed request-line target, not `indexOf`/`startsWith` over the header window (B2 exact route match, 25 `indexOf` and 14 `startsWith` branches replaced by a route table).
- Grep: `grep -nE 'commandCheck\(' src/command_functions.cpp | wc -l`
  `grep -nE 'else if.*==\s*0|commandCheck\(' src/command_functions.cpp`
  `grep -rnE 'indexOf\(|startsWith\(' src/web_functions/web_functions.cpp`  (route matching by substring)
- Flags/tools: project lints `command_ladder_lint.py`, `command_name_scan.py`, `check_commands.py`; `test_command_match`.

### E1-13 Repetitive ladder rungs want a table, and the table needs its own lint
- Home: §26.5 Sequential-Prefix Command Dispatch (Shadowing)
- Status: extends
- Rows: 13 | Yield: medium
- Evidence:
  - D2-06 / DRY-24: 120 on/off toggle branches (58 matched pairs, 184 `save_settings` calls) each repeating about 17 lines; six echo styles
  - D2-07: 71 `--set<X> <value>` branches repeat store+save+echo (25-line median, 1845 lines)
  - CMD-OFFSETS: every arm hand-counts its argument offset (15 distinct offsets: `msg_text+9`, `+10`, `+11`)
  - D5-03 / DRY-R01: 109 `paramName.equals(...)` branches in two chains; table candidate saves 4 to 7 KB per web env
  - D2-01 (neo): the toggle table was inserted into a commented-out block, no failure because thunks stay referenced
  - D2-06b: `node_sset*` are `int`, `mesh on` clears its bit (inverted), `ina226 on` must call setup after `save_settings()`
  - CMD-NUMPARSE: 68 `sscanf` sites, no non-numeric check; `--txpower abc` range-checks a stale variable
- Draft:
  - **Copy-pasted rung bodies and hand-counted offsets:** setters, toggles and web get/set branches repeat one shape 50 to 120 times; each copy hand-counts `strlen("--name")` (15 distinct offsets), repeats store+save+echo and picks one of six echo styles, so a rename or a new space breaks it silently and the invariants (mask clear leaves bits 16 to 31, post-hook order, inverted storage, argument parse failure) are kept by luck. Table dispatch (`COMMAND_TOGGLES` with a mask-pair column and a post-hook column; `wsParams[]` for web) removed about 6.0 kB on ESP32 and 4 to 7 kB per web env. *Check:* count branches of identical shape (`tools/arch_duplication.py`, `CLONES-MECH` found a 3-line snippet repeating 140 times); the table must be verified in both directions mechanically (no row is intercepted by an earlier rung; no command is both a table row and a hand rung; every mask has a register; `toggle_table_lint.py`); the self-test of the lint must run against a fixture, not against the live source, and be mutation-checked (a table inserted inside a comment compiled clean). Arguments are parsed by one helper with parse, range and store (no `sscanf` result ignored).
- Grep: `grep -c 'sscanf' src/command_functions.cpp`  (row: 68 sites)
  `grep -nE 'msg_text *\+ *[0-9]+' src/command_functions.cpp | wc -l`  (hand-counted offsets)
- Flags/tools: `test/golden/toggle_table_lint.py`, `settings_schema_lint.py`; mutation check by deleting a row.

### E1-14 Flag variables and continuation flags steer distant code
- Home: NEW SECTION "Structural Health: Size, Control Flow, Dead Code"
- Status: new
- Rows: 8 | Yield: medium
- Evidence:
  - C-09 / F4-3: `commandAction` is 7 chain segments (8 breaks) sharing an 11-flag continuation (`bReturn` 83 set-sites, `bInfo`, `bPos`), about 190 set-sites; `--info` matches at :719 and executes at :4694
  - CMD-FAMILIES: the BLE/JSON register printer tail (about 700 lines) is a second dispatcher keyed on nine outer flags
  - DR-16: `bHeyFirst` cleared by the HEY block before the telemetry condition read it, so first telemetry waited a full timer
  - D4-W6a-CONVBUF: `memcpy(convBuffer)` sat inside the EXTUDP block while the relay path depended on it, coupled by two textually duplicated conditions
  - CLK-PING-01: head-page clock froze because "ping configured" was tested instead of "pong page shown"
  - up#587: debug output compiled out unless `DO_DEBUG=1`, inconsistent mixing of `DEBUG_MSG` and `bBLEDEBUG`
  - NtpAsync `requestNow()`: overwrote `_nextDueMs` while `loop()` ignores it when `_pendingSince != 0`
- Draft:
  - **Flag variables carry control flow across distance:** a bool set in one branch and consumed in an epilogue hundreds of lines later (11 shared continuation flags with about 190 set-sites; `TG_BRETURN` meaning "return after this rung", where one fix made the ladder fall through and saved "ON" as the via callsign, neo-K121), or a flag cleared by one block before another reads it (DR-16), or two blocks coupled only by the same condition typed twice (D4-W6a-CONVBUF), make the program order the contract. *Check:* for each flag with more than 3 set-sites list setters and readers (grep the name, not just the declaration); every reader must be reachable from every setter in the intended order; replace flag chains by a return value or a result struct; where one condition guards both a producer block and a consumer block, hoist the producer above both so the dependency is by data, not by textual repetition. Never reuse a flag as a second signal (E1-22).
- Grep: `grep -nE '\bb(Return|Info|Pos|Weather|NodeSetting)\b *= *true' src/command_functions.cpp | wc -l`
- Flags/tools: manual; mutation test (flip the flag).

### E1-15 A service gated inside an unrelated feature block
- Home: NEW SECTION "Structural Health: Size, Control Flow, Dead Code"
- Status: new
- Rows: 4 | Yield: medium
- Evidence:
  - ETH-01: `ethLinkPoll`, heartbeat and DHCP lease refresh nested inside the `bGATEWAY` block; a gateway-off webserver-on node never renewed its lease
  - C25: NTP harvest, DHCP renew, Ethernet link poll inside `if(bGATEWAY)`: a gateway-off node got 545 NTP timeouts and 0 replies in 9.1 h; `kissStop()` inside the enable guard left the port open after `--kiss off`
  - D1-09b: nRF52 heartbeat recovery nested under `if(!neth.hasIPaddress)`, so a live link with a silent server never recovers
  - P-08: gates must be symmetric; what a node with IP but no gateway needs sits outside `if(bGATEWAY)`; new web routes ESP32-guarded though the file also serves RAK
- Draft:
  - **Service nested in an unrelated enable block:** link polling, DHCP renewal, NTP harvest and teardown calls grow by accretion inside the block of the feature that first needed them (gateway block, `if(!hasIPaddress)`), so nodes that run the service without the feature (gateway off, web on) never get it, and an off-switch inside its own enable guard never runs (`kissStop()`). *Check:* for each periodic service (NTP, DHCP, link poll, heartbeat, KISS/TCP stop) write down its true precondition (network up, not "gateway on"); confirm it sits in a block that tests only that; check teardown is reachable when the feature is off; compare the two main loops (ESP32 vs nRF52) gate by gate (E1-01); a soak with the feature disabled and the network enabled finds it (545 NTP timeouts in 9.1 h).
- Grep: `awk '/if *\(bGATEWAY\)/,/^    }/' src/nrf52/nrf52_main.cpp | grep -nE 'ntp|dhcp|ethLink|heartbeat'`  (adapt per file; list services inside the gateway block)
- Flags/tools: soak test with feature off; twin test of both loops.

### E1-16 Early return, `continue` or missing `else` skips the shared tail or splits a chain
- Home: NEW SECTION "Structural Health: Size, Control Flow, Dead Code"
- Status: new
- Rows: 12 | Yield: high
- Evidence:
  - BPF9: `pos++` at loop end, so a plain `continue` after a drop hangs on the emptied slot
  - up#1288 / 40c1c47d: `--aprswx on/off` rows lost `TG_BRETURN` / the status rung returned before the tail, so the phone got no node settings
  - neo-K121: first fix via `TG_BRETURN` let the ladder fall through to the argument stage and saved "ON" as via callsign
  - CMD-CHAIN-ELSE: missing `else` between `setowngw`/`setownms` and between `setl76k` and the softser block splits the chain (harmless only because every predecessor returns)
  - up#778: nRF52 main loop lacked the `else { iReceiveTimeOutTime = millis(); }` when the TX queue is empty, so `RX_TIMEOUT_FIRE` never fired and a stalled SX1262 stayed silent 46 s
  - D2-06-ELSE: the `else` introducing a rung sits at the end of the previous rung's `#if` group; removing rungs broke five boards while Heltec V3 and RAK passed
  - C22: dedup evaluated after its own `addLoraRxBuffer()`; `addTxRingEntry()` -1 for three reasons read as back-pressure
  - lora setlog (rca-2): counter attached to the `else` branch only, so a dup counter skipped own/GWI-injected ids
- Draft:
  - **Control leaves before the shared tail runs:** `return`, `continue` or `break` inside a ladder or loop skips the epilogue (phone settings reply, state update, index advance, teardown), a missing `else` splits an else-if chain into fresh ifs, and a counter or hook attached to one branch undercounts the other (BPF9 `continue`; up#1288; CMD-CHAIN-ELSE; up#778; setlog DUP counter). Guard macros make it worse: an `else` that ends a previous rung's `#if` group disappears on boards that exclude the previous rung (D2-06-ELSE). *Check:* for each loop with an advance statement at the bottom, find every `continue`; for each handler that returns early, list what the common tail does (reply to app, `save_settings`, persist, hook, counter) and confirm the early paths either do it or must not; for each `if` that is not preceded by `else` inside a chain, confirm the predecessors all return; build the full env sweep after editing a guarded ladder; assert order with a test (dedup after the gate that counts, not before).
- Grep: `grep -nB1 -E '^\s+if *\(commandCheck' src/command_functions.cpp | grep -vE 'else|^--|\}|commandCheck'`  (rungs not preceded by else; expect many, then check each predecessor returns)
  `grep -rnE '\bcontinue;' src/txring_functions.cpp src/lora_functions.cpp`
- Flags/tools: gcc `-Wimplicit-fallthrough`, `-Wmisleading-indentation` (WAVE0.2-b found `s_listen_fd = -1;` unguarded after an `if`).

### E1-17 Tautological, unreachable and "false by call context" conditions
- Home: NEW SECTION "Structural Health: Size, Control Flow, Dead Code"
- Status: new
- Rows: 27 | Yield: high
- Evidence:
  - prodlock-3 / PROD-LOCK-POSTIME: after the lower bound 300, `node_postime > 0` is always true; `--postime 0` gives 300 s, six times the position airtime
  - RF-03: nRF52 `--setcountry 7` validated in ESP32 units: `node_bw != 125 && != 250` always true, so every call forced defaults
  - MH-01: `msg_last_hw & 0x7F` stores our own board type, so the `0x80` marker test always passes and the pre-4.35 discard gate cannot fire
  - UDP-D3 / udp-consolidation-D3: `if(!bGATEWAY)` always false on nRF because the handler only runs inside `if(bGATEWAY)`; nRF gateways never displayed server DMs; the twin test ran with `bGATEWAY=false` and could not see it
  - MH-02: `imin` initialised -1 and never assigned, so the evict-oldest branch never runs
  - 13d28041: hemisphere flip tested swapped letters (`lat 'W'`, `lon 'S'`) and never fired
  - ALT-33 / 6d833289: two byte-identical branches; nested `if` tested the same flag twice
  - census-A1: 34 bool/int functions whose every return is one constant, 34 judged, 9 hazardous; Clock `SaveAlarm`/`SaveClock` both `return false`
  - G14: `parseTimestamp` requires 19 characters, the builder emits 14, so boot clock recovery never ran
  - RX_IRQ_STALE_EARLY: gate RSSI < -126 dBm never fires since ambient RSSI is -113 to -90 dBm
- Draft:
  - **Condition that cannot vary:** a comparison that is always true or always false because the value was clamped just before (`node_postime > 0` after a lower bound), a range written in the wrong unit (ESP32 MHz vs nRF52 Hz, RF-03), a mask that removes the tested bit (MH-01), a guard that is false by call context (`!bGATEWAY` inside a gateway-only handler, UDP-D3), a variable initialised -1 and never assigned (MH-02), swapped-letter tests (13d28041), an RSSI threshold outside the physical range, a parser whose accepted length differs from the builder's emitted length (G14 19 vs 14). The compiler is silent; a green suite that never reaches the branch stays green. *Check:* (1) for each clamp or range check, ask what values reach the following branch and whether both arms are reachable; (2) for each guard inside a handler, trace the callers: is the guarded state possible there? (3) for each bool-returning function, check that not every return is the same constant (census-A1: 34 sites, 9 hazardous; init functions typed bool that always return true feed tables that later branch on the dead failure arm); (4) for each parser/builder pair compare the accepted and emitted lengths; (5) enable `-Wduplicated-cond -Wduplicated-branches -Wlogical-op` and review the new warnings (not enabled in the project today); (6) write a reachability test: each branch of the condition is executed once, and the twin test must run in the state the platform really has.
  - **Dead guards that must be audited, not deleted blindly:** `#if 0`/`#if 1` is rare (1 site `#if 0`, 28 `#if 1` all in ported vendor UI, census-B3a), so the live risk is in value-level dead branches, not in `#if 0`.
- Grep: `grep -rnE '> *0 *\)|>= *0 *\)' src/command_functions.cpp | head`  (check each after a preceding clamp)
  `grep -rnE '^\s*#\s*if\s+0|if\s*\(\s*(0|false)\s*\)' src`  (row census-B3a: 1 site `#if 0`, none `if(0)`)
- Flags/tools: gcc `-Wduplicated-cond -Wduplicated-branches -Wlogical-op -Wtype-limits`; cppcheck `knownConditionTrueFalse`, `identicalInnerCondition`; reachability tests.

### E1-18 Never-defined, misspelled or unconditionally overridden guard macros
- Home: §20.5 Compile-Time Configuration Drift
- Status: extends (verify against §20.5 text; this adds the never-defined scan with the project's measured figures)
- Rows: 11 | Yield: medium
- Evidence:
  - census-B3b: 661 guard macros tested in src, 40 never defined in `src/variants/include/boards/tools/platformio.ini`; 12 judged: 6 dead or mis-named, 4 library-provided, 2 deliberate off-switches
  - dm-store-F14 / F8-8 / BUF-LADDER: `ENABLE_SBUFFER` and `ENABLE_TBEAM` defined nowhere, so two of five size-ladder branches are dead but documented as live
  - N-25-A1 / N-25b: `GPS_BAUDRATE_SOFTCHECK` defined unconditionally overrode 15 per-variant settings, making the ISR variant dead on all boards
  - neo-W7-2: ENABLE_* typo `ENABLE_MCU811` in `vision-master-e290` never effective; `#undef` opt-out is silent on a typo
  - CQ-03: `HEAP_TEST`, `T_DECK_SPIFFS`, `T_DECK_POS` defined by no env, so SD persistence compiled out while the GUI switch drives dead code
  - EXTERN-BINDS-NOTHING: `extern bool bInitDisplay` with no definition anywhere, linked only because nobody reads it
  - census-B3c: `INSTRUMENT` vs `INSTRUMENT_ENABLED` spelling
  - CQ-10: the scanner cannot detect macros tested by `#if` but defined by no env
- Draft:
  - **Guard macro that no build defines:** `#if FOO` where FOO is never defined, misspelled (`INSTRUMENT` vs `INSTRUMENT_ENABLED`), defined unconditionally over a per-variant option, or documented live while dead makes code that compiles in no env (40 of 661 guard macros in the census; examples: `LORA_ISR_DEBUG` (5 sites, all ISR traces inside `#if defined BOARD_RAK4630` so the flag is a no-op elsewhere, C-06), `HEAP_TEST` (6), `T_DECK_SPIFFS` (7), `ENABLE_SBUFFER`, `ENABLE_TBEAM`, `DISABLE_APPLINK`, `BATT_LOW_VOLTAGE_DEEPSLEEP`, `XPOWERS_CHIP_AXP2101` (21, library-provided)). A green build cannot tell: undefined macros evaluate to 0 in `#if` and false in `#ifdef`. *Check:* run the scan "macros tested in `src` minus macros defined in src, variants, include, boards, tools and platformio.ini" (list in `/tmp/audit-research/w2/macro-never-defined.txt`; each hit needs a look because a framework or library may define it); classify each as dead, mis-named, library-provided or deliberate off-switch; add `-Wundef`; use a presence/sentinel scheme with `#error` if both an option and its `_DISABLED` form are defined (neo-W7-2); a macro default must be set once in `configuration_default.h` with `#ifndef`, never as an unconditional `#define` in a source file.
  - **Extern with no definition and macro-only dead code:** `extern` declarations that bind to nothing link only while no one reads them (EXTERN-BINDS-NOTHING, found by widening the extern lint).
- Grep: `grep -rhoE '#\s*if(n?def)?\s+[A-Z_][A-Z0-9_]*|defined\([A-Z_][A-Z0-9_]*\)' src | sort -u` then diff against `grep -rhoE '(-D *|#define +)[A-Z_][A-Z0-9_]*' src variants include boards tools platformio.ini | sort -u`  (the census method, 661 tested / 40 undefined)
- Flags/tools: gcc/clang `-Wundef`; `tools/code_audit_scan.py` extension (CQ-10); per-env preprocessor dump (`-dM -E`) comparison.

### E1-19 Dead code, vestigial data and commented-out alternative implementations
- Home: NEW SECTION "Structural Health: Size, Control Flow, Dead Code"
- Status: new
- Rows: 31 | Yield: medium
- Evidence:
  - D2-04: about 55 lines of commented-out branches and two dead `#ifdef` blocks left in the dispatcher; D2-06-COMMENT: the toggle table landed inside a `/* TEST */` comment and compiled clean
  - PT-01-8: `node_utcoff` hard-coded 0.0, conversion commented out while `strTELE_UTCOFF` is filled (dead timezone path)
  - 648 (PositionToAPRS): the intended alternation INA226 vs weather exists only as commented-out `TEST` lines (unfinished design, same code upstream)
  - DEADCODE-LIST: five strictly zero-reference functions found, 82 other "<=1 ref" candidates were false positives
  - DEADFILES-22K: about 22,500 lines of unreferenced vendored fonts and MCU backends, 0 bytes in any image (`-gc-sections`)
  - W3-ACKID-DEAD / auto_join / node_gpsbaud: persisted and exported fields nothing reads or counts; dead LoRaWAN leftovers survive because the struct is the wire format
  - d9566bb4 / 165 / UPSTREAM-REVERT-0901: legacy router and fail-soft repairs became dead after upstream reverts; 68ee6dcf dead BLE and safeboot paths
  - BP-07: `onRefuse()` provably dead (constant `BP_NOTICE_NONE`) so a message dropped after acceptance got no notice
  - census (stub TODOs): 25 TODO/FIXME, 7 on behaviour paths
- Draft:
  - **Dead remnants, kept either as code or as comment:** functions with zero callers (init_scan, direction_parse, WZ_GPS_RejectCount), files in the compiled tree (`.orig`, `src/code_review/`, 47 of 48 vendored fonts, per-MCU shims), persisted fields nothing reads (`node_ackid`, `node_gpsbaud`, `auto_join`), whole paths made dead by a revert (`PP/DIST fail-soft`) and commented-out alternative implementations (D2-04, PT-01-8, 648) mislead audits (one `#if` branch read as live, one comment as the spec) and cost review time; dead data in a persisted struct cannot be removed without shifting every offset. *Check:* (1) strict zero-reference scan of every function (`census`: 5 dead functions, 82 candidates were false positives, so confirm by build-map or `-Wunused`); (2) `-ffunction-sections -Wl,--gc-sections -Wl,-Map` to see zero-byte objects; (3) grep commented-out code (`^\s*//\s*(if|else|case|commandCheck)\(`, `/\*.*commandCheck`); a commented-out block is either deleted or turned into an `#if` with a named macro and a ticket; (4) for each persisted field find a reader; (5) after an upstream revert, re-check the fork's repairs for the reverted feature. A dispatcher edit must assert that exactly one live `toggleApply(` site exists (D2-06-COMMENT).
  - **Stubs that report success:** `return false` bodies whose callers ignore the result (Clock `SaveAlarm`/`SaveClock`) persist nothing silently (census-A1e); list TODO/FIXME on live paths and judge each.
- Grep: `grep -rnE '^\s*//\s*(if|else if|else|case|for|while)\b' src --include='*.cpp' | wc -l`  (commented-out control flow)
  `grep -rnE 'TODO|FIXME' src --include='*.cpp' --include='*.h' | wc -l`  (row: 25 total, 7 on behaviour paths)
  `grep -rnE '#\s*if\s+0' src`
- Flags/tools: gcc `-Wunused-function -Wunused-variable`; linker map; `cppcheck --enable=unusedFunction`.

### E1-20 Global state bus: extern counts, file-scope mutables, hidden statics
- Home: §1.5 Global Shared State (Known)
- Status: extends (1.5 is a table of the buffers; it lacks the extern census, the duplicate-declaration check and the hidden-static test hazard)
- Rows: 15 | Yield: medium
- Evidence:
  - census (extern): 521 `extern` declarations in headers plus 230 inside `.cpp`; `loop_functions_extern.h` 290, `lv_obj_functions_extern.h` 66, `WisBlock-API.h` 43; "the global state bus of the firmware"
  - GLOBALS-261 (earlier count): 261 externs, 423 globals, only 12 atomic; most modules untestable without seams
  - census (file-scope): `loop_functions.cpp` about 277 non-const globals (29 static), `lv_obj_functions.cpp` about 127, `esp32_main.cpp` about 80
  - F6-dup-extern: seven duplicated `extern volatile int transmissionState` in one file; SIMP-30: `strSOFTSERAPP_ID` declared twice
  - CA-parser: one `aprsmsg` struct reused for LoRa and UDP decode, would race if concurrent
  - UDP-D6: nRF52 UDP handler writes server payload into the shared LoRa scratch `RcvBuffer` that OnRxDone also fills
  - D1-04 W3: one global `Preferences preferences` shared by load and save is the cause of the lifecycle defect
  - Stage 0.4 `dm_stats.cpp`: file-static 8-slot send-time table with no reset hook; tests must prime it
  - DISPLAYMUX / N-13: dead spinlock left with comments claiming protection
- Draft:
  - **Global state bus and hidden statics:** a single header declares most shared state (`loop_functions_extern.h` 290 externs of 521 in headers; 261 of 423 globals at the earlier audit, 12 atomic), and `loop_functions.cpp` owns about 277 mutable file-scope variables. Every module reaches everything, so nothing compiles natively without stubs, concurrency reasoning needs the whole tree, and a duplicate or width-mismatched `extern` links silently. Hidden statics (a send-time table without reset hook, one decode struct reused by two transports, one scratch buffer shared by two tasks, one `Preferences` handle for load and save) make tests order-dependent and races invisible. *Check:* count `extern` per header and per module (`grep -rnE '^\s*extern ' --include='*.h' src | awk -F: '{print $1}' | sort | uniq -c`); find declarations repeated or at different widths (`MHEARD-EXTERN`, F6-dup-extern); for each shared scratch buffer or decode struct list every writer and its task; for each file-static in a testable module require a reset function; group state by owner (RadioState, DisplayState, NodeConfig) when a module needs more than about ten externs; remove stale `volatile`/mutex/spinlock whose users are gone (DISPLAYMUX, N-13: 14 over-synchronised flags, 2 of 14 not real defects) because a wrong comment about protection misleads race hunts.
- Grep: `grep -rnE '^\s*extern ' --include='*.h' src | wc -l`  (row: 521 in headers; 230 more in .cpp: `grep -rnE '^\s*extern ' --include='*.cpp' src | wc -l`)
  `grep -rnE '^\s*extern ' src | sed -E 's/.*extern +//' | sort | uniq -d`  (duplicate declarations)
- Flags/tools: `-Wredundant-decls`; clang `-Wextern-initializer`; link-time ODR check (`-flto -Wodr`).

### E1-21 Two sources of truth for one value
- Home: §16.3 Settings Concurrency (M6)
- Status: extends (M6 covers the bool-plus-bit shadow; this adds twin variables, ring-versus-table status, live-versus-stored UI and two owners)
- Rows: 21 | Yield: high
- Evidence:
  - STATE-28: about 30 to 60 bool globals mirror `node_sset*` bits, updated at about 94 sites; `bGATEWAY` forced false at boot without clearing the persisted 0x1000 bit (note: the concrete `--info` contradiction was REFUTED in the catalogue, the two-source structure stands)
  - SIMP-30: `posinfo_hdop` (int) and `fposinfo_hdop` (float) twins; several paths set only the int, the display and the web page read different sources
  - WEB-04: delivery ticks read from a 20-slot own-message ring rotated by every own frame; fix: durable `own_msg_status` table, one setter `setOwnMsgStatus` for nine state writes
  - C19-TWO-TRUTHS: struct initialiser `node_wifion=true` vs NVS load default false; GUI handlers writing `meshcom_settings` directly
  - C19-WEBLIVE: web setup page renders live values into the boxes that write stored values
  - LED-02: RM override never recorded, `bCHARGE_LED` keeps the console value
  - RAK-NETMODE-01: hard-coded `node_netmode == 0` next to `infoNetModeLabel()`
  - up#1277 1.3: two sources set the clock (NTP each pass vs GPS module clock), display flickered :12 :13 :12; TM-34 three competing WiFi reconnect owners
  - NBR-FW-01: firmware letter stored twice, the slot copy has no reader in `src/`
- Draft:
  - **Same fact stored or derived twice:** a bool next to its persisted bit (STATE-28), an int next to its float (SIMP-30), a status ring next to a status table (WEB-04), a stored value next to a live reading rendered in the same input (C19-WEBLIVE), a struct default next to a load default (C19-TWO-TRUTHS), a label function next to a hard-coded branch (RAK-NETMODE-01), two clock sources, two reconnect owners (TM-34), two depth notions (BPF10: index distance vs `txRingDepth()`). Readers choose different copies and the display, the web page, `--info` and flash disagree; boot-time overrides change the RAM mirror and not flash. *Check:* for each value, list writers and readers of every copy (grep both names); each boot-time override reconciles with flash; there is one setter and one getter (typed accessor, `setOwnMsgStatus`, one `viaCanonical()` for the stored form); one owner per periodic duty (reconnect, clock); a settings field has exactly one default, one range, one owner file (E1-23); tests set the value through every door (console, web, BLE, RM) and read it back through every display (`--info`, web, JSON export).
- Grep: `grep -rnE 'b(GATEWAY|MESH|GPSON)\b *=' src | wc -l`  (shadow bool writers; compare with `node_sset` bit writers)
  `grep -rn 'posinfo_hdop' src`
- Flags/tools: `settings_persist_lint.py`; read-back tests.

### E1-22 Overloaded fields, in-band sentinels and reused flag bits
- Home: NEW SECTION "Global State, Overloaded Fields, Lockstep Tables" (place after §17.6)
- Status: new
- Rows: 16 | Yield: high
- Evidence:
  - ALT-31: retransmit state packed into one overloaded byte `ringBuffer[i][1]` (status enum, tick counter, timer vs magic 0x15) plus a parallel `retryCount[]` zeroed at 5 enqueue sites
  - ALT-35: `bOneButton` ("user pressed key") reused as display-invalidate flag, grew from 1 to 2 sites
  - C15-SENTINEL: relay status byte 0xFF classifies all UDP traffic as `MSG_PRIO_NORMAL`; sentinel "none" dropped a user message whose text was "none"
  - CHG-01..04: `--gateway pos` and `--netconsole off` cleared bit 15 of `node_sset3`, the charge-LED marker
  - D2-05: three spellings of bit clear coexist (`&= ~0x0020`, `= x & 0x7FDF`); the `& 0x7Fxx` form also clears bit 15
  - WX-01 / ACKCANCEL-3: `node_sset2/3/4` have no free bit (sset3 clamped at 65535)
  - up#1284 1.1/1.2: `node_lat` holds magnitude with hemisphere in a second field, a caller passed magnitude where signed degrees were expected; the RAK GPS branch stored signed
  - QRT-F7: the 20-entry own-id ring also holds every forwarded server message, so own reflected messages are no longer recognised after about 10 minutes
  - dm-s1-F8: outbox-full refusal reused the back-pressure nack and rewrote `bp_episode_origin/dst`
- Draft:
  - **One field, two meanings:** a byte holding state plus counter plus magic threshold (ALT-31), a button flag used as a repaint request (ALT-35, any other consumer sees phantom presses), a status bit in a mask another command clears (CHG-01: bit 15), a ring that stores both own and foreign ids (QRT-F7), an emitter reused for a different purpose (dm-s1-F8), a value that is magnitude here and signed there (up#1284), an in-band sentinel (0xFF, "none", -20, 999) that a legitimate value can equal (C15-SENTINEL). Each reuse is valid until a second consumer arrives. *Check:* for every flag, bit and sentinel list all writers and readers and the meaning each assumes; no new member without a free bit audit (`node_sset3` full, `node_sset4` no free bit): add a typed member; mask operations use `&= ~MASK` with a named constant (audit each `& 0x7Fxx` form); sentinels are out-of-band (separate valid flag or enum) and a test feeds the sentinel as a real value; coordinates carry one convention across the tree (signed degrees) with named conversion helpers (`nodeSignedLat()`).
- Grep: `grep -rnE '& *0x7F[0-9A-F]{2}\b' src/command_functions.cpp | wc -l`  (row D2-05: about 40 sites of mixed bit-clear spellings)
  `grep -rn 'bOneButton' src`
- Flags/tools: `-Wconversion`; named-mask lint; boundary tests with the sentinel value as input.

### E1-23 Parallel arrays, tables and lists kept in lockstep by hand
- Home: NEW SECTION "Global State, Overloaded Fields, Lockstep Tables"
- Status: extends (17.6 has one parallel-array bullet, ALT-31; the settings schema and struct-per-platform cases are new)
- Rows: 18 | Yield: high
- Evidence:
  - D1-05: settings fields enumerated by hand in six places (`config_json` table, `esp32_flash.cpp` 112 fields / 322 refs, `nrf52_flash.cpp` 106 / 146, `command_functions` 119 / 679, `web_setup` 35, `settings_sanitize`); a new field needs six edits
  - D1-04 / DR-12 / neo-20: `struct s_meshcom_settings` defined twice (esp32_flash.h, WisBlock-API.h, 182 identical lines, 23 rows drifted); fix: one `meshcom_settings.h` X-macro and a member-level fail-closed gate
  - CPP-E06: ODR violation, `s_meshcom_settings` and `_ui_setting` defined differently per platform separated by `#ifdef`
  - D1-06: `s_meshcomcompat_settings` frozen snapshot drifted; a new field is copied from uninitialised memory on migration
  - SIZE-M07: `cfg_fields` vs `settings_schema::kFields` vs struct, two parallel tables (5.5 KB + 4.8 KB) in every ESP32 image
  - F8-2a: two hand-maintained NVS key lists (read and write) with no shared schema; nRF52 raw struct image with two marker bytes
  - W3-PERSIST-AUDIT: 8 RUNTIME fields persisted, 25 persisted fields absent from the export table, 16 platform-only
  - MC5-1: three parallel topology tables (13/21 matrix rows, 10 to 80 MHeard entries per board)
  - ALT-31: parallel `retryCount[]` zeroed at 5 enqueue sites
- Draft:
  - **Parallel structures that must agree and are edited by hand:** one list of settings appears as a struct per platform, a JSON table, two NVS key lists, a setter ladder, a web table, a sanitize range table and a frozen compat struct; a new field needs six edits and a missed one silently never persists, is invisible to export, or is clamped differently (DR-13; sanitize ranges disagree with config_json min/max, DOC-04-VALID: node_bw 0..500 accepted, only 0/125/250/500 sanitized). Positional evidence lies (a stale "not in flash" divider above persisted fields). Per-slot state in parallel arrays (`retryCount[]` beside the ring) must be zeroed at every enqueue site. *Check:* count the places a settings field is spelled (`grep -c fieldname` by file); the cure the project used is one X-macro schema (`settings_schema.h`) generating struct, JSON, NVS and sanitize tables, plus a member-level gate (every struct member by `offsetof/sizeof` is in the schema or in the "deliberately not persisted" list, never both) and lints for persist, schema and read-back; fold parallel arrays into one per-slot struct; count `sizeof` with `static_assert`; one query layer so no reader keeps a private copy of topology fields (`nbr_views`).
- Grep: `grep -rn 'node_bw' src | awk -F: '{print $1}' | sort | uniq -c`  (one field, how many files spell it)
  `grep -rn 'retryCount\[' src`
- Flags/tools: X-macro schema; `static_assert(sizeof(...))`; `test_settings_members`; `settings_schema_lint.py`; ODR check with `-flto -Wodr`.

### E1-24 Magic numbers, hand-copied constants and unchecked buffer-size relations
- Home: §25.2 Magic Numbers and Buffer Size Constants
- Status: extends (25.2 lists names to grep; it lacks "defined but unused", "two constants that must satisfy a relation", and unit/scale in names)
- Rows: 22 | Yield: high
- Evidence:
  - BUF-CONST / F3-b: `MAX_CALL_LEN 20` and `LONGNAME_MAXLEN 20` referenced nowhere while the real field is `node_call[10]` (declared 3 times); no `static_assert` in compiled code (one in the whole codebase, CA-BND04)
  - BLE size limits (issue-mh-json): unnamed 298 / 255 / 245 / `blelen+2` limits; the builder checks `MAX_MSG_LEN_PHONE-2` which never fires
  - BUF-LADDER / ALT-33: the 5-branch ring-size ladder: `heltec_t114` and `t_echo` (256 KB nRF52840) fall into the reduced-RAM ESP32 fallback and get larger rings than RAK4631, safe only because consumers use the same macro
  - TYPE-MAGIC: 0x15 retry threshold, `0x7Fxx` masks, `POWER_NOT_SET=-20` duplicated, `track_freq` sentinel 999
  - prodlock-5: setter lower bound 15, loops send only at `node_pingtime > 29`; 15..29 stored and never pinged yet silence HEY
  - HEYINFO-unused / LB-consts: `HEYINFO_INTERVAL` unused, `NBR_GW_HOLD_MIN` literal, retry comment says 20 ticks while code is 21
  - dm-s21-F4: callsign stored with `strncpy` 9 chars but compared over 10
  - APRS-0386: atxt limits disagree (storage 39 bytes, web `maxlength` 25 UTF-16 units, wire cap 25 bytes)
  - neo-W7-1 / ALT-33: ring sizes and RF macros copied across variants
  - neo-105: `getExtern()` reply buffer 163 B hand-computed; fix derives it from `MC_PATH_LEN/MC_PAYLOAD_LEN`
- Draft:
  - **Hand-copied constant with an unchecked relation:** a limit written as a literal at several sites (298/255/245; 19/39; 0x15; 999; 1000 vs 1024 wrap), a constant defined and unused (`HEYINFO_INTERVAL`, `MAX_CALL_LEN`), or two constants that must satisfy an inequality (setter bound 15 vs consumer threshold 29; `RM_POLICY_WINDOW_MS > RM_REJ_WINDOW_MS + 60 s`; `callsign` store length vs compare length) and no code or test to enforce it. Buffers sized by hand-computed sums go stale when a field grows (neo-105). *Check:* for each size/limit macro grep users: zero users means it is a lie (BUF-CONST), a literal equal to a macro's value means a missing use; for each pair of constants that must relate, add a `static_assert` (`RM-NOANS-01` pinned by `static_assert`; `MESHCOM_TITLE` against `SOURCE_VERSION`; `sizeof`-derived buffers) or a test that fails when one moves; units and scale go in the name or comment and are checked (CR scale, MHz vs Hz); put one `buffer_sizes.h` with `static_assert`s between producer and consumer arrays (proposal, open); keep wire offsets (+6, +10, +36) behind a packed layout witness struct.
- Grep: `grep -rn 'static_assert' src | wc -l`  (row CA-BND04: one in the whole codebase at the 2026-05 audit; re-count)
  `for m in MAX_CALL_LEN LONGNAME_MAXLEN HEYINFO_INTERVAL; do echo $m $(grep -rw $m src | wc -l); done`  (defined and unused)
  `grep -rnE '\b(245|298|255)\b' src/loop_functions.cpp src/phone_commands.cpp src/command_functions.cpp | head`
- Flags/tools: `static_assert`; `-Wunused-macros`; `-Wconversion`.

### E1-25 Comments, docs and IDs restate the code and drift from it
- Home: NEW SECTION "Structural Health: Size, Control Flow, Dead Code"
- Status: new
- Rows: 23 | Yield: medium
- Evidence:
  - N-25-cmt: first-boot comment claims `bGPSON` is enabled (it is not); `delay()`/`yield()` comments claim they prevent TWDT (only `esp_task_wdt_reset` does)
  - dm-s0-F8 / RM-NOANS-01: comment or text says 60 s / 75 s, constant is 30000 ms / `RM_NOANSWER_MS` 171 s; fix pinned by `static_assert`
  - ack-heard-foreign-msgids: comments claimed the LoRa relay path inserts foreign ids into `own_msg_id[]` (false); the wrong comment hid why the bug was gateway-only
  - WIRE-03: wire-format doc 11 contradicted source in 10 places (anchors stale by 50 to 2000 lines, max 255 vs 254, ACK 12 vs 13 bytes); WIRE-04: CR comment documents the wrong index scale
  - neo-119: battery-cadence comment "30 s, behaviour-equal" true only for nRF52; ESP32 filter ran 60x slower
  - DISPLAYMUX: comments claim `pendingDisplayMsg` is spinlock-protected after the lock was removed
  - D1-04 divider: "// nicht im Flash" stale: `max_hop_text` and a 13-field block below it are persisted
  - F8-16 / TD-16-COLLISION / MH-02-COLLISION: four disjoint finding id namespaces; two different MH-02
  - F2-head: pipeline diagram labels OnRxDone as IRQ context and orders RX->dedup->decode; real order differs
- Draft:
  - **Comments and docs that restate numbers or protection claims:** a comment states a timeout, a lock, a unit, a scale, an order or "this does not X"; the code changes and the comment stays, then misleads the next audit (DISPLAYMUX comments claiming a spinlock; N-25-cmt TWDT; ack-heard comments; 60 s vs 30000 ms; CR index scale). Docs that quote line numbers drift 20 to 700 lines (F8-16); contract docs disagree with source (WIRE-03 10 places, storeslots 1..100 vs 50, 25 vs 26 commands); finding ids collide across namespaces. *Check:* for every comment that names a number, unit or protection, grep the constant it describes; turn the claim into a `static_assert` or a test where possible; docs cite function names, not line numbers; a normative table plus a test per fact (doc 11 section 1.8); finding ids are unique across audit files (one index, a verdict column that means "fixed in tree", and commits cite the id); do not use positional hints (a divider comment) as evidence of persistence: derive from the calls.
- Grep: `grep -rnE '(spinlock|mutex|atomic|thread-safe|protected by)' src --include='*.cpp' --include='*.h' | head -50`  (each claim needs a lock behind it)
  `grep -rnE '[0-9]+ ?(s|ms|sec|seconds)\b' src/*.h | head`  (numbers in comments next to a constant: compare)
- Flags/tools: `static_assert`; doc anchor-by-name check; a finding index.

### E1-26 Core files that compile in no native test environment
- Home: NEW SECTION "Testability Seams and Twin Tests" (place after §17.4)
- Status: extends (§17.4 asks "can core algorithms be unit-tested natively"; no measure or inventory)
- Rows: 16 | Yield: high
- Evidence:
  - CQ-06 / SEAMS-C28: `loop_functions.cpp`, `esp32_main.cpp` in no native `build_src_filter`; 528 green cases never exercised the BP wiring in `sendMessage`; strncat fix and map-timer fix shipped without regression test
  - TG-callsite: `command_functions.cpp`, `loop_functions.cpp`, `esp32_main.cpp`, `nrf52_main.cpp`, `lora_functions.cpp`, `web_functions.cpp` (about 40k lines) compile in no native env; a green helper suite proves the helper, not that production calls it correctly
  - TEST-39: `aprs_functions.cpp`, `command_functions.cpp`, coordinate conversion had zero coverage; 261 externs and Arduino `String`/`Serial` blocked native compile; only `Regexp.cpp` was a clean seam
  - BUF-NATIVE / F6-8: the first native env compiled only `Regexp.cpp`/`regex_functions.cpp`; untrusted-data parsers never ran against malformed input (why F6-3 went unseen)
  - F7-5: without `ESP32` defined `loop_functions.h` pulls the nRF52 `WisBlock-API.h`; `debugconf.h` pulls `net_console.h`/WiFi/Stream
  - N-25-test / GPS-01-test / TLM-04-test: baud scan, UART drain, `sendExtern` argument order only provable on the bench; a bare `pio test -e native` re-runs only existing suites and gives false pass
  - NTP-01: nothing tests the serial command parser on any command
- Draft:
  - **Core logic in files no test environment can compile:** the highest-consequence code (command ladder, OnRxDone, main loops, send paths, web router) sits in translation units absent from every native `build_src_filter` because they pull the framework, `String`, `Serial`, RadioLib and 261 externs; a green suite then proves helpers, not wiring, and a fix ships untested (CQ-06, TG-callsite, TEST-39). Measure: for every source file, list the native envs whose filter compiles it; report the lines compiled in no native env (about 40k lines in six files at the 2026-11 review). Project figures after the remedy: 132 of 265 headers claim to be pure and Arduino-free, 249 native test directories. *Check:* build the inventory (`docs/test-suite-map.md` and `tools/suite_map.py`); for every file in no native env ask which decision logic it holds and which test would break if it changed (a source-pin test counts only as a fallback, E1-28); security- or field-critical parsers must run natively under ASan/UBSan and a fuzz harness (`native_aprs`, `native_aprs_fuzz`); bench-only proof is stated as a gap, not as coverage.
- Grep: `grep -n 'build_src_filter' platformio.ini | head`  (what the native envs compile)
  `python3 tools/suite_map.py --write`  (project: regenerates the suite inventory)
- Flags/tools: native Unity envs, ASan/UBSan, libFuzzer, line coverage `tools/coverage_native.sh` (about 4 min).

### E1-27 Decision logic welded to hardware calls: extract a pure header and prove equivalence
- Home: NEW SECTION "Testability Seams and Twin Tests"
- Status: extends (§17.4 states the principle; this adds the recipe, the worked list and the proof method)
- Rows: 59 | Yield: high
- Evidence:
  - CA-CSMA / W0.6 / 8e6b8c9f: CSMA arithmetic welded to a random draw in `lora_functions.cpp` (which drags RadioLib); carved into `csma_timing.h`, 10 cases, PRNG call order unchanged
  - FORMAL-02 / ack_rx_core.h: decision part of `handleACK()` extracted, differential test against the frozen former code; the extraction exposed a read of `payload[0]` before the size check
  - census recipe: pure function taking `now` and scalars, caller applies the result (`ack_rx_core.h`, `csma_timing.h`, `command_match.h`, `ring_index.h`, `deferred_save.h`, `batt_pipeline.h`, `backpressure.h`, `beep_core.h`)
  - rm-storage-12: interface-only header with per-platform cpp; fix: header-only codec `rm_nodes_store.h` tested with torn bytes, thin adapters
  - extern-radio TCP: transport made pure with injected `TcpIo`, HMAC and clock
  - formal-jobs / B-APRS-PATH-01: BMC jobs over 15 GB; same logic as a range scan plus one copy proved in 11 s / 445 MB after behaviour-identical restructuring
  - d787c11b / d528d071: `work_webpage` head loop (Arduino `String`, 256-byte stack cookie) replaced by `web_request.h`, byte-for-byte differential rig over 1,247 corpus requests
  - census-structure: five welded examples (esp32_main.cpp:4085 RX timeout, OnRxDone, commandAction, sendMessage, nrf52_main.cpp:3040 CSMA wait)
- Draft:
  - **Decision logic welded to hardware:** a decision (back-off, RX timeout deferral, ACK classification, display redraw gate, deferred save, ring enqueue, LED mode, status text) is written inline between `millis()`, SPI/GPIO, `Serial`, display and queue calls, so it can only be tested on the bench. Census examples: RX timeout decided inline with `millis()` delta, `receiveFlag` deferral and radio IRQ polling (`esp32_main.cpp:4085`); OnRxDone parsing, dedup, ACK and gateway decisions interleaved with TX ring, display and phone queue; `sendMessage` formatting and ring access together. *Check:* for each decision, ask whether it can be a function of scalars (`now` passed in, no globals, no Arduino `String`, no hardware include) returning an action the caller applies; the recipe that worked: carve into an Arduino-free header, keep the old code as a frozen oracle (`ack_rx_ref.h`, `rm_ref.h`, `applink_ws_ref.h`) and run a differential test over corpus, exhaustive small inputs (all inputs up to 5 bytes) and random noise (200k frames) with the delta list whitelisted exactly; add wrap tests for `millis()` arithmetic; keep PRNG/call order unchanged and say so. A header that claims to be pure carries its origin note (function and file it was carved from). Rewrite for verifiability when a model checker blows up (counters depending on whole byte history, `memcmp` over variable length, division in counter output): bounded loops, one reject path, division-free output, proved equal by differential host tests.
  - **Seam hygiene:** the header must not pull `WiFi.h`, `Stream`, or a platform struct (F7-5); stubs that shadow production headers are lint-checked declaration by declaration (`twin_stub_lint.py`) so a drifted stub cannot pass.
- Grep: `grep -rLE '#include *<Arduino.h>|#include *"Arduino.h"' src/*.h | wc -l`  (candidates for pure headers; census: 132 of 265 claim it)
  `grep -n 'millis()\|digitalRead\|Serial\.' src/ack_rx_core.h src/csma_timing.h`  (expect no hits in a pure header)
- Flags/tools: native Unity envs; differential/frozen-oracle tests; `native_aprs_fuzz`; BMC only on explicit request.

### E1-28 Source-pin tests where logic stays welded, and tests that mirror the code
- Home: NEW SECTION "Testability Seams and Twin Tests"
- Status: new
- Rows: 14 | Yield: medium
- Evidence:
  - DR-16 / test_drift_dr16_gates: contract test over the source text of the gate lines; fails if a platform drops a term or `bAllStarted` is ported to nRF52
  - D2-07 order pins: "stor" must never swallow `--store*`; argument rung above plain rung; no rung after an opening `#if`
  - census-C5 (notes): only 3 of 25 `src/`-reading suites strip comments; cure: strip comments, slice to the enclosing function, assert order not presence
  - test_mesh_policy_sites: pins "rx_relay" within 8000 characters of `checkMesh(aprsmsg)`, relay gate leaves little margin
  - TG-4.3e / TG-4.3g: hand copy of the settings struct with a 25-byte field vs 150 in production; logic proven on a hand-written mirror that already drifted from `txring_functions.cpp`
  - extern-radio TXQ: test mirrors firmware ring-status values and predicates by hand
  - AUD-F8: `String` shim `substring(from>to)` returns "" while real Arduino swaps bounds
  - CLK-PING-01: wiring pinned by source-text tests
- Draft:
  - **Source pins as a fallback, with their known weakness:** where decision logic cannot be extracted, tests grep the source for a call or condition (`*_SRC_ROOT` mutation override in 9 files; DR-16 gate lines; D2-07 rung order). They hold a fixed defect but fail in three ways: comments left in (a dead block satisfied the pin: D2-06 parser took a dead compress block as first ladder line), a window that grows (8000 characters), presence instead of order. *Check:* a pin strips comments, slices to the enclosing function, asserts order, and has a mutation proof (delete the call and the test fails); count: 3 of 25 `src/`-reading suites strip comments in the census. Tests must not re-implement the unit: a hand-copied struct or predicate mirror (TG-4.3e, TG-4.3g) cannot fail on a production change; shims must match the real library on edge cases (`String::substring`, `micros` wrap).
- Grep: `grep -rln 'repo_slurp\|repo_fopen\|_SRC_ROOT' test | wc -l`  (suites that read source; check each strips comments)
- Flags/tools: mutation override env var per suite; comment-stripping reader; `test_b10_pins_catch_mutations`.

### E1-29 Twin tests, drift matrix and differential merge procedure
- Home: NEW SECTION "Testability Seams and Twin Tests"
- Status: new
- Rows: 21 | Yield: high
- Evidence:
  - twin-diff: pass condition is not an empty diff but that the committed before-diff equals what current dumps produce; a drift row flipping agree/differ, even a deliberate fix, fails until regenerated
  - FORMAL-02-UDP / ac4a7638: two per-platform UDP handlers merged into one; every datagram run against frozen copies (111,884 frame pairs), deltas whitelisted D1..D5 asserted exact and every class asserted exercised
  - UDP-twin-blind: twin test sets `bGATEWAY=false`, a state the nRF handler never runs in; goldens report "37 agree, 0 differ" while D1-D3 exist
  - UDP-DR05 / REG-03 / M3-01: drift matrix verdict "no-op difference" contradicted by D2; 10 of 29 decided drift rows name no asserting test
  - DR-14 / DR-15 / DR-03: deliberate nRF52 asymmetry (SPI shared with SX1262) read as a bug by two readers and a comment failed twice to stop them; twin test pins call count and order
  - DRIFT-MATRIX: 23 named ESP32/nRF52 drift bugs measured via twin-diff, each needs a verdict before unification; default winner ESP32
  - G1-SCOPE: seven of nine unification units had no hardware before-picture
  - U3 / U2: each copy built as its own binary and compared against its own committed baseline
- Draft:
  - **Test the drift, not only the merged result:** when twins must stay separate (open decision, deliberate asymmetry) a twin test runs the same inputs through both copies and pins "same effect or deliberately pinned different" against committed baselines (U1/U2/U3 dumps; `twin_diff.py --check`; `twin_stub_lint.py` checks stubs declaration by declaration). When the twins are merged, run every input through the frozen old copies and the new code and whitelist the deltas exactly (D1..D5), asserting each class is exercised. *Check:* each drift row has a verdict and an asserting test (M3-01: 10 of 29 had none); the twin test runs in each platform's real state (gateway on for the handler that only runs there: UDP-twin-blind); a deliberate asymmetry gets a test and a comment that names the reason (DR-14: shared SPI bus) so the next reader does not "fix" it; check the stub's declarations against the real header. A golden captured from the code under change cannot prove it (G1-SCOPE): use the frozen oracle or hardware goldens.
- Grep: `python3 test/golden/twin_diff.py --check`
  `ls test | grep -i twin`
- Flags/tools: `twin_diff.py`, `twin_stub_lint.py`, `test_gateway_service_twin`, `test_udp_frame_twin`, `test_serial_command_twin`.

### E1-30 God file / God object (classic)
- Home: NEW SECTION "Structural Health: Size, Control Flow, Dead Code"
- Status: new
- Rows: 1 | Yield: medium
- Evidence:
  - SIMP-27: `loop_functions.cpp` 4,758 lines (about 5000+ later) mixing display rendering, ring management, APRS beaconing, telemetry and string utilities plus about 200 file-scope globals
  - (see also E1-20 for `loop_functions_extern.h` as the global bus and E1-10 for the size census)
- Draft:
  - **God file / God object:** one module owns display, queues, beaconing, telemetry and utilities and exports 290 externs; every change touches it, every upstream merge conflicts in it, and no unit is replaceable. *Check:* count the distinct responsibilities (include groups, globals by topic) in the top files; a module that serves more than three unrelated subsystems is split along seams (display, txring, beacon, strutils) by verbatim extraction, one commit per seam, with the differential proof of E1-27; the project did this for `web_functions.cpp` (six commits) and partly for `loop_functions.cpp`.
- Grep: `grep -c '^#include' src/loop_functions.cpp`
- Flags/tools: `tools/arch_metrics.py`; include-graph tools (include-what-you-use).

### E1-31 Leaky and circular header dependencies (classic)
- Home: NEW SECTION "Structural Health: Size, Control Flow, Dead Code"
- Status: new
- Rows: 1 | Yield: low
- Evidence:
  - F7-5: without `ESP32` defined, `loop_functions.h` pulls the nRF52 `WisBlock-API.h`; `debugconf.h` pulls `net_console.h`/WiFi/Stream, blocking native compiles (the real blockers were not those the plan named)
  - (notes) BLD-01 no include guard; INCLUDE-ORDER-MAXMHEARD per-board macro defined after the header that uses it
- Draft:
  - **Headers that pull platform or sibling headers:** a low-level header includes a high-level one (debug header including the network console), a header selects a platform header by macro, or a header lacks a guard, so include order changes semantics and native builds need shims for unrelated platforms. *Check:* compile each header alone (`-fsyntax-only` with the native flags); list includes that cross layers (core headers including `WiFi.h`, `Stream`, `WisBlock-API.h`); detect cycles with an include-graph tool; per-board macros are defined before first use or by the build system, never after the header that reads them.
- Grep: `for h in src/*.h; do echo "#include \"$h\"" | g++ -fsyntax-only -x c++ -Isrc - 2>&1 | head -1; done`  (header self-containment; adjust flags)
- Flags/tools: include-what-you-use; `-H`; `pcc`/`cpp-dependencies` cycle check.

### E1-32 Boolean-parameter explosion (classic; no MeshCom instance)
- Home: NEW SECTION "Structural Health: Size, Control Flow, Dead Code"
- Status: new
- Rows: 0 | Yield: low
- Evidence: none in MeshCom history; general C/C++/embedded knowledge (nearest instance: the 11 `TG_*` continuation flags and the `bReturn` family in `commandAction`, E1-14)
- Draft:
  - **Boolean-parameter explosion:** a function takes three or more `bool` or flag parameters (`send(msg, true, false, true)`), so call sites are unreadable, argument order mistakes compile, and the number of behaviours doubles per flag. *Check:* grep for calls with two or more literal `true/false` arguments; replace by an options struct, an enum, or separate functions; add a test per flag combination that reaches production.
- Grep: `grep -rnE '\((.*\b(true|false)\b){2,}.*\)' src --include='*.cpp' | grep -v 'if\|return\|=' | head`
- Flags/tools: clang-tidy `readability-avoid-bool-parameters` (not run on this tree).

### E1-33 Unification and refactor side effects: the merge changes behaviour it was not meant to
- Home: NEW SECTION "Structural Health: Size, Control Flow, Dead Code"
- Status: new
- Rows: 9 | Yield: medium
- Evidence:
  - D4-W6a-T5SEM: display unification copied other board's semantics (gps_vsat/speed=0 on invalid sentence) onto a board that never ran them; reverted, additive parts kept
  - BATTWAIT-FAN: one 500 ms timer also drove T-Beam-1W fan/NTC control; unifying to the slower battery cadence would delay fan spin-up by up to 30 s on a 1 W PA
  - R2-01-REPMIX: REP encode mixed two structs; collapsing would be a silent behaviour change
  - neo-K122 / F4 / F5: merge silently dropped upstream's KISS tap and `--via` BLE answer because the fork restructured the function the "ours" resolution targeted
  - fr-autofix-regression: an over-eager `ruff --fix` stripped a type assertion
  - UP-04: upstream fixed the same `map_point` NULLing as the fork (double fix to reconcile)
- Draft:
  - **Refactor changes behaviour silently:** unifying two copies into one, hoisting a block, merging timers or taking "ours" in a merge can copy semantics onto a board that never had them (T5SEM), change the cadence of an unrelated duty (the fan on the battery timer), mix two structs (REP), or lose an upstream hunk when the surrounding function moved (KISS tap, `--via` echo). *Check:* every unification lists the behaviour deltas per platform and board before editing and has an operator verdict (E1-29); after any merge where the fork restructured code, re-grep the upstream hunks that touched the restructured function and add a stub-counter test that fails without each; a timer shared by two duties is split, not slowed; repo-wide autofix is its own wave with own verification after feature waves.
- Grep: `git diff upstream/dev...HEAD -- src/FILE | grep '^-'`  (upstream lines the fork dropped, per restructured file)
- Flags/tools: stub-counter tests; golden before/after on per-board envs.

## Top patterns

**Per-platform twins drift, and a fix lands on one platform only (E1-01, E1-06, E1-29).** The nRF52 UDP-RX copy (`nrf_eth.cpp`) had nine drifts against ESP32 in one pair (D1-01a..h): ACK level 0x01 instead of 0x02, no unconfigured-source guard (an nRF gateway could radiate `XX0XXX` GATE frames), `bGATEWAY_NOPOS` ignored, a 3-byte "GAT" datagram that crashed on a negative `memcpy` length; `checkSerialCommand` lacked the NUL guard, so UART noise hung the parser. The census counts 19 ESP32/nRF52 pair drifts, and the twin files are only 0.06 to 0.26 similar. *Check:* list every function present in both platform trees, ask the twin question for every diff, give each difference an operator verdict before unifying, and run a twin test in each platform's real state plus a differential run against frozen copies. → §17.6

**The dispatcher is one 8259-line function with 361 sibling `if` rungs where order is the contract (E1-12, E1-13, E1-11).** `commandCheck` is a prefix compare, so `--softser app` hides `--softser app0`, the status rung `aprswx` swallowed `--aprswx on/off` (the app got no settings), `--msgid` after `--msg` would run `--msg`, and a second `--setowndns` handler is unreachable. Only an exact-token rule plus a table with its own lint removed the class. *Check:* for each pair where one command is a prefix of another confirm the longer is first or matching is exact-token, test each form reaches its own handler, run `command_ladder_lint.py` and `toggle_table_lint.py`, and flag any function above the metrics tool's top bucket (over 800 LOC: 6 of 1,032). → §26.5

**One predicate or rule hand-copied N times, and the copies disagree (E1-03, E1-04).** "Ping is active" in five copies and three variants silenced HEY forever; the I2C bus-reset board list in nine places missed `BOARD_E22_S3` (bus hang); seven of eight NaN guards compared `cpress` instead of their own buffer, so `/H=nan` went on air; eight hex decoders and two URL decoders, each with its own policy. *Check:* grep two or three tokens per rule, count sites, diff the copies, and replace by one function or capability macro with a differential test; read every run of 3+ near-identical blocks as a table. → §17.6

**Both `#if` arms are live and the file name lies (E1-07).** `batt_function_old.cpp` (1017 lines) is compiled for Heltec V2/V3/V4, T114, T-Echo, RAK and T-Deck Pro; `batt_functions.cpp` serves the `USE_NEW_BATT` boards (12 variants, later 13/17); a battery-detect fix landed in the TU the reporting board does not link. *Check:* enumerate build targets per arm before calling any file dead or a copy master, confirm with a `#pragma message` probe, and name both files in the fix. → §17.6, M5

**Core logic compiles in no native test environment (E1-26, E1-27).** `loop_functions.cpp`, `esp32_main.cpp`, `command_functions.cpp`, `lora_functions.cpp` and the web router (about 40k lines) sit in no native `build_src_filter`; 528 green cases never touched the back-pressure wiring in `sendMessage`. The remedy that worked: a pure Arduino-free header taking `now` and scalars (132 of 265 headers, 249 native test dirs), a frozen oracle copy and a differential test. *Check:* inventory which source files no native env compiles, and for each welded decision extract a pure function, run it against the old code over corpus, exhaustive small and random inputs. → NEW §17.7 Testability Seams

**Conditions that cannot vary and guards false by call context (E1-17, E1-18).** After the lower bound 300 `node_postime > 0` is always true, so `--postime 0` gives 300 s (six times the airtime); `if(!bGATEWAY)` inside a gateway-only handler never fires, so nRF gateways never displayed server DMs and the twin test, run with `bGATEWAY=false`, could not see it; 40 of 661 guard macros are defined nowhere. *Check:* trace the values and the callers behind every clamp and guard, write a reachability test, enable `-Wduplicated-cond -Wduplicated-branches -Wlogical-op -Wundef` (not on today), and run the never-defined-macro scan. → NEW §27 Structural Health

**Global state and two sources of truth (E1-20, E1-21, E1-22, E1-23).** `loop_functions_extern.h` declares 290 externs (521 in headers, 230 more in `.cpp`); about 30 to 60 bool globals mirror `node_sset*` bits at about 94 sites; HDOP was held as int and float twins; one flag (`bOneButton`) doubled as a repaint request; settings fields were spelled in six places until one X-macro schema. *Check:* count externs per header, list writers of every mirrored value, and add a member-level gate so a struct member is in the schema or the exempt list, never both. → §1.5, §16.3, NEW §17.7 (E1-22/E1-23)

**Measure before recommending a merge or a split (E1-09).** A "duplicated" figure in a plan was a sum of function lengths, not an overlap; a per-board `power_controls.cpp` merge would touch vendored code for zero binary gain; an extraction estimate fell from 5 to 8 sessions to 1 to 2 once the closure (7 globals plus 3 stubs) was counted. *Check:* re-derive every headline number with its stated command (`tools/arch_duplication.py`, 12-line window; `tools/arch_metrics.py`), and after any fix grep for siblings of the same shape. → §17.6

## Proposed new sections

### NEW SECTION "Structural Health: Size, Control Flow, Dead Code" (place after §26, as §27)
- Scope: file and function size, complexity and nesting, flag-steered control flow, early exits, tautological conditions, dead code and God objects, comment and doc drift, and refactor side effects.
- P-ids: E1-10, E1-11, E1-14, E1-15, E1-16, E1-17, E1-19, E1-25, E1-30, E1-31, E1-32, E1-33 (E1-18 stays in §20.5; E1-12/E1-13 stay in §26.5).
- Intro: Structure is a defect source, not a style matter: in the MeshCom audits the oversized dispatcher, the flag chains and the guards that cannot be false hid or caused field bugs. Measure first (lines, CC, NEST, PP per function; externs per header; branch reachability), then read the worst offenders for control flow that skips a tail or gates a service inside the wrong block.

### NEW SECTION "Testability Seams and Twin Tests" (place after §17.4, as §17.7)
- Scope: which core files compile natively, extraction of pure decision logic, source-pin tests as a fallback, twin and differential tests against frozen copies.
- P-ids: E1-26, E1-27, E1-28, E1-29.
- Intro: Code that cannot be compiled in a host test is unverified however many bench runs pass; the audit measures how much of `src/` no native env covers and checks that welded decisions were carved into Arduino-free headers. Where the code stays welded or two copies must stay apart, the test pins the behaviour (source pin, twin test) and the audit checks the pin can fail.

### NEW SECTION "Global State, Overloaded Fields, Lockstep Tables" (place after §17.6, as §17.8)
- Scope: overloaded fields and sentinels, parallel arrays and tables kept in step by hand (with the cross-references to §1.5 extern census and §16.3 shadow state).
- P-ids: E1-22, E1-23 (E1-20 stays in §1.5, E1-21 in §16.3).
- Intro: A value with two meanings, or a fact spelled in six places, fails the first time a consumer or a field is added. The audit lists the writers and readers of every flag, bit, sentinel and settings field and prefers one schema generating all the tables.

## Unassigned

- 90 CHARS-01-glyphs (from: campaigns-1): rendering reproducibility of a glyph set (freetype version), not a structure pattern.
- 94 render_pages.py (from: campaigns-2): doc generator regex coupled to markup; tooling, no code structure.
- 345 HW-FLEET (from: quality): fleet share figures, a prioritisation input, not a defect pattern.
- 348 server vs firmware HEY path (from: rca-1): server-side track, outside firmware scope.
- 362 SENS-04/05 (from: release): "cause not stated".
- 466 dm-store-F6 (from: archive-defects-2 2nd): ring sizing measurement, belongs to the dedup topic.
- 468 ACK-01-draft (from: archive-other-1 2nd): rejected fix draft, no pattern.
- 471 nbr_matrix text edges (from: archive-other-1 2nd): protocol semantics.
- 475 F4 sendMessage/sendExtern inline (from: archive-other-2 2nd): stack depth, belongs to the stack topic.
- 477 LVGL dirty-area (from: archive-other-2 2nd): UI invalidation.
- 493 OPT-D15 (from: backlog-2 2nd): encode/decode round trip loses a sub-version; wire topic.
- 515 GPS-11-gaps, 517 lora_rx_park, 519 tdeck_update_header_standby, 526 LED-09: board/feature gaps or fix-of-fix with no structural mechanism.
- 539 census-A15, 541 CEN-4, 542 CEN-15, 577 udp_hold, 579 AppLink 5.4 kB, 614 R3-01: heap/SPI/RAM sizing, belongs to memory and bus topics.
- 558 R2-01 mheard codec, 559 neo-55, 564 B11, 571 WEB-CR-BLANK-01, 658 F3-22, 662 F7-3: memory-safety or input-validation topics.
- 582 2ade9625-dht, 604 up#1277 2.5: block-local objects never reaching `begin()` (could fit E1-20 hidden statics, only two rows, mechanism is object lifetime).
- 583 304414f1-ack, 586 2ce8872e, 597 up#1186, 640 node_utcoff, 646 I-REG-GCB, 647 BL-02, 654 NBR verdicts, 656 F3-4b (-Wvla flags), 670 test_aprs_reencode, 695 pos_filter, 618 MC-SPECTRAL, 621 C25b: other topics.
- Spot-check list (contradictory or unverifiable):
  - DRY-20 variant counts differ by source: 12/15 (checklist M5), 13/17 (row 106, 375), "12-13 / 15-17" (row 272).
  - STATE-28 (row 529) says the concrete `--info`-contradicts-flash example was REFUTED, while row 299 and the checklist M6 state it as confirmed; E1-21 cites the structure, not the example.
  - commandAction size: about 4860 lines (SIMP-26, 2026-07), 5,935, and 8259 (census heuristic, column-0 to column-0); E1-11/E1-12 cite the census figure and mark it heuristic.
  - GLOBALS-261 (261 externs, 423 globals) vs census (290 in `loop_functions_extern.h`, 521 in headers): different dates and scopes.
  - C-07 (row 100) vs F1-5 (row 378) vs D4-03 (row 311): layering direction of `showMHeardTDECK`/`ui_deckpro.cpp` was first documented backwards and is unresolved between D4-03 and F1-5.
  - PLATFORMS-POWER (row 312, merge proposed) vs F4-5 (row 383, merge plan dropped).
  - OPT-D5 (row 499, premise rejected: SPI shared) vs D1-09a (row 288, "starves its TX ring", open): E1-01 and E1-29 cite both; the nRF52 `sendUDP` asymmetry is deliberate per DR-14.
  - DRIFT-MATRIX (row 319) says "23 named drift bugs DR-01..DR-17": count and id range do not match in the source row.
  - NTP-01 (row 67) is a doc/code contradiction flagged open; classified under E1-17 on the strength of the row text only.
  - Rows marked inferred or "cause not stated" used only as support: 109, 110, 116, 117, 413, 416, 432, 442, 687, 693.

## Coverage ledger

rows in topic file: 702; assigned: 661; unassigned: 41; patterns: 33 (new 15, extends 18, covered 0)
