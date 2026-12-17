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

- **Upstream PR (operator 2026-12-17):** everything is layered on the unpushed `pr/fork-catchup-20261213` and pushed
  as one large PR once the bench tests pass. Upstream issues opened 2026-12-17: #1413 group 9 relay (G9-01), #1414
  HN from every node, HEY 30 min, gateway HEY bound, truncation veto, #1415 gateway sign-off (GWUP-01), #1416 NAT
  reconnect (W7).

## Waves

| Wave | Content                                                                                                      | Status |
| ---- | ------------------------------------------------------------------------------------------------------------ | ------ |
| W0   | read-only: HN-vs-HEY load balance, baseline cancel/inference rates on the previous commit                    | done   |
| W1   | A G9-01 + GW hold, B HN-RELAY-01 + TRICKLE-30, B2 GWUP-01 policy header, C test_inject hooks (4 in parallel) | done   |
| W2   | TRUNC-VETO (row field, replay reference)                                                                     | done   |
| W3   | full host gate, INSTRUMENT build on DK5EN-1/-14/-90, bench checks                                            | done   |
| W5   | GWUP-01 reconnect fix (bench finding of W3)                                                                  | done   |
| W6   | gateway HEY gap bound to Imax (bench finding of W3, mixed fleet)                                             | done   |
| W7   | NAT reconnect: reopen on a new local port after 3 min server silence (operator 2026-12-17, P-0445)           | done   |
| W8   | generic GPS power-off on `--gps off` and at boot (upstream #1406 generalised, operator 2026-12-17)           | done   |
| W4   | docs: BACKLOG, RESUME, review doc v1.9 section, MC5 doc refs, NBR concept 5.4, release notes, HB9CU answer   | done   |

## Campaign closed (2026-12-17)

- All waves done; bench PASS for W3, W5, W6, W7 and W8.
- Upstream: layered on `pr/fork-catchup-20261213` without the fork test hooks and opened as PR #1417 (closes #1408-#1416).
- Released in fork release `v4.41a.12.17` (17.12.2026).
- Open after the merge: `/sync-upstream`; field effect of HN from every node on airtime (estimate only); GPS power-off on V4, 1W, T114, FakeTec on hardware.

## W7 and W8 results (2026-12-17)

- **W7 NAT reconnect, bench PASS** on DK5EN-1 (Heltec V3, WiFi) and DK5EN-90 (RAK4631, Ethernet), official server:
  - Silent server (`--srvip 192.0.2.1`): first port change exactly 3 min after the last server frame (13:27:35 /
    13:27:49), the second 6 min later (13:33:35 / 13:33:49), gateway sign-off H in between.
  - Server back (`--srvip 0.0.0.0`): BEAT within 1 to 12 s on the rotated port, HG again, no further change.
  - Forced change on a healthy link (`--inject portrot`): first BEAT after 84 s (DK5EN-1) and 68 s (DK5EN-90), i.e.
    90 s after the last KEEP accepted on the old port; no duplicates, no further change, outage buffer `held 0`.
  - Advisor APPROVED with S1-S4 applied; twin 23/23, `test_gw_port_rotate` 8/8, red on the old code.
- **W8 generic GPS power-off, bench PASS** on DK5EN-92 (T-Beam v1.2, AXP2101), read back from the PMU:
  `--gps off` -> `[GPS];rail;ALDO3;0`, 0 satellites; reboot with GPS off -> rail off again at boot; `--gps on` ->
  `ALDO3;1`, UBLOX detected, GPS clock, fix with 7 satellites. Other boards: build and source pins only.
  - Advisor: REWORK (FakeTec `--gps on` never re-powered, V4 reset sequence, TX release), fixed by a fresh implementer,
    second pass APPROVED; its two should items (FakeTec settle 1000 ms, PMU rail settle) applied by the orchestrator.
- Bench summary: `tools/bench/runs/harness/g9hn-w3-20261217.summary`.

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

## W3 (2026-12-17): bench run, operator asked for every testable combination

- Host gate `--stage 1,2` on `927d9143`: PASS. INSTRUMENT build of `3d095355` on DK5EN-1 (Heltec V3, GW, MESH on),
  DK5EN-14 (T-Deck+), DK5EN-92 (T-Beam), DK5EN-90 (RAK, GW); identity guard ok, 2 dBm. Captures:
  `tools/bench/runs/harness/g9hn_cap.py` (net console, RAK serial paced 16 B / 80 ms), logs `g9hn-<ssid>.log`.
- PASS: (1) HN from GW+MESH node (DK5EN-1) and nRF52 GW (DK5EN-90, after clearing a leftover ping mode);
  (2) rxdrop removes the call from HN (after `--nbrreset`, the HN freshness is 60 min); (3) G9 need set on ESP32 relay
  (DK5EN-1) and nRF52 relay (DK5EN-90), `fakegw` takes effect on the next HEY of A; (4) `trk=1800` on DK5EN-1 and -90;
  TRUNC-VETO 3 cases via `--injectraw` on DK5EN-1 (ESP32 only, nRF52 answers unsupported); GWUP-01 H after 65 s
  silence, HG after the 5 min guard, neighbours follow within 5 s.
- FAIL -> W5: a UDP reconnect announced "H" at once (receive stamp cleared by `gwLinkSetDest()`), held 5 min.
- PASS (long run 10:10-11:25): GW hold expiry exactly 90 uptime minutes (`GW|4|DK5EN-92|1|HG` 09:54:21 ->
  `GW|94|DK5EN-92|0|EXP` 11:23:46 on DK5EN-90); no EXP of real gateways on new nodes; HN parsed in both directions
  between old (`596c04fb`) and new firmware; HEY/HN airtime per node measured (`g9hn_airtime.py`).
- FINDING -> W6: new gateways were silent 58 min (DK5EN-90) and 46 min (DK5EN-1); the old-firmware DK5EN-14 (45 min
  hold) dropped their GW flag for 13 and 2 min.
- Summary: `tools/bench/runs/harness/g9hn-w3-20261217.summary`. Cleanup done: airgap off, fakegw off, setlog off,
  mock and captures stopped, all four nodes back on the current image.

## W5 (2026-12-17): GWUP-01 reconnect fix, committed

- `gwLinkAnnounceAlive()` (`src/gw_link_status.*`): last frame of any destination, kept across `gwLinkSetDest()`,
  dropped when stale or gateway off; `gwAnnounceTick()` uses it. `gwLinkServerAlive()` (#1324) unchanged.
- Tests `test_gw_link_status`: fail-before 3 red, pass-after green, two mutations red. Advisor APPROVED, 3 should-fix
  applied. Gate `--changed`: 5346/5347 ok (1 skip in `native_topo_shadow`, untouched), inventory regenerated.
- Bench DK5EN-1 (fixed image): reconnect to mock and to the same server, guard open: 0 announce lines in 2 min each;
  H 65 s after the last frame (09:56:49 -> 09:57:54); HG 5 min later; DK5EN-90 and the old-firmware DK5EN-14 follow
  within 1 s.

## W6 (2026-12-17): gateway HEY gap bound to Imax

- Cause: the F6 exemption (`heyShouldSuppress`, `src/hey_policy.h`) only asked "last own HEY >= Imax old" at each
  trickle decision. After a topology reset the ramp decisions (60 ... 960 s) came too early and the next one a full
  Imax later: up to about 2 x Imax of silence.
- Fix: a gateway is not suppressed when `since_last + next_decision >= Imax`; `heyNextDecisionMs()` mirrors the
  doubling and the ENABLE_SOFTSER extra (bound 40 min there). Steady state unchanged; at most one extra HEY per ramp,
  trickle HEYs of a gateway at least Imax - 960 s = 14 min apart.
- Tests `test_hey_policy`: ramp simulation (shot x topology-change phase, restart without HEY, repeated topology
  changes) red against the old rule (1890 s gap), green after; mutations `>` for `>=` and dropped extra red. Advisor
  (Opus) APPROVED, 3 should-fix applied (independent interval step in the simulation, more scenarios plus the
  airtime bound, SOFTSER comment).
- Bench PASS: W6 image on all four nodes, 11:37-13:10: max HG gap 30.0 min on DK5EN-1 and DK5EN-90, min 14 min,
  no GW flag expiry on any node. Scoped gate green.

## W4 (2026-12-17): docs done

- BACKLOG rows G9-01, HN-RELAY-01, TRICKLE-30, GWUP-01, TRUNC-VETO; RESUME; review doc third check; MC5 doc 4.5/4.10
  and decision 12 (stale line refs replaced, MC4 field trial noted); NBR concept 5.4 addendum; HB9CU answer corrected
  (status, load balance roughly neutral, 5 min flap guard). Release notes follow at the next fork-nightly.

## Follow-ups

- **W7 vs reflector (code reading 2026-12-17, `MeshCom-Reflektor` `rakgw.cpp`, internal only):** sessions are keyed
  by callsign; a KEEP from a new IP:port is dropped while the old entry lives (`TIMEOUT_GATEWAY_S` 90 s after the
  last accepted KEEP), then the call registers fresh. After a port change expect 90-120 s without BEAT/downlink, no
  duplicates; the first BEAT re-arms the rotation timer (next try only after 6 min), so no loop. Bench expectation
  for a forced `--inject portrot`: replies again after about 90-120 s. The official server is not verified.

- **Mixed fleet:** nodes on older firmware keep a 45 min GW hold; with W6 a new gateway sends HG at least every
  30 min, so only a lost HG clears the flag there (fails safe: more relaying). Document in release notes.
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
