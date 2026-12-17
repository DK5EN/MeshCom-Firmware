# Campaign G9-HN (2026-12-17): group 9 fix, HN from every node, HEY every 30 min, gateway sign-off

Resume point of this campaign. Input: HB9CU / HB9VQQ study v1.9, answer in
[antwort-hb9cu-relay-vorschlaege-20261217.md](antwort-hb9cu-relay-vorschlaege-20261217.md).

## Operator decisions (2026-12-17)

- **G9-01:** for a text to group 9, a neighbouring gateway stays in the need set. Pinned to group 9, no setting.
- **HN-RELAY-01:** every node sends HN, relays and gateways included. HN interval stays 15 min, decoupled from HEY.
- **TRICKLE-30:** `TRICKLE_IMAX_S` 15 -> 30 min.
- **GW hold:** `NBR_GW_HOLD_MIN` = 3 x HEY interval = 90 min.
- **GWUP-01 (HB9VQQ proposal 3):** a gateway whose server stopped answering (`gwLinkServerAlive()`, 65 s) announces
  "H" at once via `heyGatewayChanged()`, back to "HG" on the first server frame, at least 5 min between changes.
  `bGATEWAY` itself stays set.
- **TRUNC-VETO:** a truncated HN report ('+') also vetoes the symmetry assumption when our SNR of X >= the weakest
  SNR X listed.
- **Upstream:** one PR later, after everything is implemented. No push, no PR in this campaign.

## Waves

| Wave | Content                                                                                                      | Status     |
| ---- | ------------------------------------------------------------------------------------------------------------ | ---------- |
| W0   | read-only: HN-vs-HEY load balance, baseline cancel/inference rates on the previous commit                    | done       |
| W1   | A G9-01 + GW hold, B HN-RELAY-01 + TRICKLE-30, B2 GWUP-01 policy header, C test_inject hooks (4 in parallel) | done       |
| W2   | TRUNC-VETO (row field, replay reference)                                                                     | done       |
| W3   | full host gate, INSTRUMENT build on DK5EN-1/-14/-90, bench checks                                            | bench open |
| W4   | docs: BACKLOG, RESUME, review doc v1.9 section, MC5 doc refs, NBR concept 5.4, release notes, HB9CU answer   | done       |

## W1 file ownership

| Owner        | Files                                                                                                                                                                                                                 |
| ------------ | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| A            | `src/nbr_matrix.h`, `src/nbr_matrix.cpp`, `test/test_nbr_matrix/`, `test/test_nbr_views/`                                                                                                                             |
| B            | `src/configuration_global.h`, `src/loop_functions.h`, `src/loop_functions.cpp` (nbrReportTick region only), `src/txring_functions.cpp`, `test/test_hey_policy/`, `test/test_nbr_report/`, txring test suite if needed |
| B2           | `src/gw_announce.h` (new), `test/test_gw_announce/` (new), `platformio.ini` (new env only)                                                                                                                            |
| C            | `src/test_inject.h`, `src/test_inject.cpp`                                                                                                                                                                            |
| orchestrator | `src/lora_functions.cpp`, `src/command_functions.cpp`, `sendHey()` + gateway tick wiring in `src/loop_functions.cpp` (after B), `src/esp32/esp32_main.cpp`, `src/nrf52/nrf52_main.cpp`, golden files, `docs/`, git    |

## Wave-start snapshot

- HEAD `596c04fb` on `fork-dev`.
- Untracked before start: `Claude outputs/`, `docs/antwort-hb9cu-relay-vorschlaege-20261217.md` (this campaign).

## W0 results (2026-12-17)

- **Load balance (estimate):** per updated node and day HN adds about 73 s airtime, halving HEY saves about 64 s
  including all relayed copies: roughly neutral (+14 %), not a reduction. Dense cells (p95, 13+ neighbours, full fleet):
  up to +0.9 % channel time. Today only 4.41a (33 % of the fleet) would get the change.
  - Basis: fleet firmware mix 2026-12-17; HEY frame database 2026-12-07 (46.7 HEY per origin and day, 4.1 copies per
    HEY); time on air from `tools/lora_corpus/toa.py` (HN about 0.88 s mean, 1.44 s at 8 entries). Assumption: halving
    the interval halves the sends (f = 0.5).
- **Baseline:** no field capture of DK5EN-98 newer than September. 2026-09-23/24 (`--nbrrelay on`, 24.5 h): 74 relays
  queued per hour, 30 cancelled per hour, 61 symmetry inferences per hour (no VETO role in that firmware). Bench night
  2026-11-22 (7.9 h): 2 SYM VETO lines.

## W1 advisor (Opus, 2026-12-17): APPROVED

- Applied: bench hooks fakegw/g9alias and `--inject` only in INSTRUMENT builds; a held GW announce shot is retried
  as soon as the 30 s floor allows; trickle exemption follows the announced role, not `bGATEWAY`.

## W2 (2026-12-17): TRUNC-VETO, committed

- New per-row byte `rpt_snr` (weakest SNR of a valid truncated HN report, not persisted, +1 B per row: +32/+64/+128 B
  by matrix family). `nbrIHearsSym()` vetoes when the assumption SNR is >= that value; equal SNR vetoes (operator).
- Advisor APPROVED; applied: `rpt_snr` cleared in `nbrLoad()` and `vBlankRow()`; tie comment.
- Gate `--changed` PASS (178 envs, 5341 cases). Orchestrator mutation check: `>` instead of `>=` turns the equal-SNR
  test red, a reversed comparison turns 5 tests red.

## W3 (2026-12-17): host gate done, bench open

- `tools/regression.sh --stage 1,2` on `927d9143`: PASS (178 envs, 5341 cases, ESP32 and nRF52 board links).
- Bench not run: a LAN sweep found only DK5EN-98 (production, off limits); DK5EN-1/-14/-92 not on the network, no board
  on USB. Needs the operator to power the nodes (ESP32 on WiFi for OTA, DK5EN-90 on USB).
- Bench plan: INSTRUMENT build (`PLATFORMIO_BUILD_FLAGS="-D INSTRUMENT_ENABLED=1"`), `--nbrdebug on`, 2 dBm, identity
  guard first. (1) a MESH-on node sends `[NBR]|RPTTX` about 5 to 7 min after boot, neighbours log `RPT`/`RPTSUM`;
  (2) `--inject rxdrop <CALL>` on A: A's HN no longer lists that call; (3) on relay B `--inject fakegw <A>` and
  `--inject g9alias on`, A with `rxdrop <origin>`: a 9999 text from the origin gives B a `NEED` with A in need, and
  without g9alias A is not in need; (4) STAT `trk_interval_s` reaches 1800 after about 1 h.

## W4 (2026-12-17): docs done

- BACKLOG rows G9-01, HN-RELAY-01, TRICKLE-30, GWUP-01, TRUNC-VETO; RESUME; review doc third check; MC5 doc 4.5/4.10
  and decision 12 (stale line refs replaced, MC4 field trial noted); NBR concept 5.4 addendum; HB9CU answer corrected
  (status, load balance roughly neutral, 5 min flap guard). Release notes follow at the next fork-nightly.

## Follow-ups

- **Mixed fleet:** nodes on older firmware keep a 45 min GW hold; a new gateway sends HG about every 30 min, so one
  lost HG clears the flag there (fails safe: more relaying). Document in release notes.
- **Own row 0 GW flag** still follows `bGATEWAY` (`lora_functions.cpp` ~1369, ~1649): local views show GW=Y while the
  node announces H. Display only.
- **Report age wrap:** `nbrPrivRptValid`/`nbrPrivRptTruncValid` compare 16-bit minutes; after about 45 days a stale
  report can look valid again for 45 min (pre-existing for complete reports). Fix: clear in `nbrSweep()`.
- **`--inject rxdrop/fakegw`** match calls case-sensitively: use uppercase calls.
- **Load:** operator 2026-12-17: HN stays at 15 min despite the roughly neutral W0 balance.

## W1 gate (2026-12-17)

- `tools/regression.sh --changed`: PASS, 178 Unity envs, 5333 cases, 0 failed; board links ESP32 and nRF52 OK.
- Expected pin changes: replay GW-EXPIRY 724 -> 602 (hold 90 min), golden macro and ini baselines regenerated (the
  macro baseline also picked up older drift: FLASH_VERSION 20261214, three vision-master-e290-otp macros), txring model
  manifest re-accepted (prio is modelled as an arbitrary set, the HN override does not change the model).
- G9 test checked by the orchestrator: red with the gateway exclusion forced on, red with a prefix match on "9", green
  with the fix.
- INSTRUMENT builds heltec_wifi_lora_32_V3 and wiscore_rak4631 (`.pio/build-instr`): SUCCESS, `[INJ];rxdrop` and
  `[GW];announce` present in both images.
