# Campaign UPNEXT-01: the next upstream PRs after #1346

**Planned 2026-11-28, started 2026-12-01. It brings the rest of our open upstream issues to PRs: #1333, the library patches #1330, #1331, #1332, #1335, #1336, and #1309, plus the WIRE-FIX-01 fixes (D5); #1340 after field time, #1311 from 2027-01-29. Everything is prepared now; the PR itself waits until #1346 is merged (D0).**

## Resume here

- **State (2026-12-02):** wave 6 done: the fork fixes since 2026-12-01 (`{CET}` restamp, EU→EU8, BLE-FB-01, web fixes, guard removal) are on the PR branch, 31 app envs build, still held until #1346 is merged.
- **State (2026-12-01):** decisions D0-D5 taken (below). Waves 1 and 3 done (port map below, `497e73f6` and the #1340 commit). Wave 4 bench done (results below). Next: wave 5 PR worktree; `gh pr create` only after #1346 is merged. PR [#1346](https://github.com/icssw-org/MeshCom-Firmware/pull/1346) still open, no review; worktree `../MeshCom-PR-next`, branch `pr/hardening-small-fixes`.
- **Order now:** wave 1 recon, wave 3 fork code (#1340, NimBLE flags), wave 4 bench (hardware available, operator plugs in on request), PR worktree prepared and gated. Wave 0 (sync) and `gh pr create` only after #1346 is merged. Check: `gh pr view -R icssw-org/MeshCom-Firmware 1346 --json state,mergeCommit`.
- **Operator decisions 2026-12-01:** D0 yes, prepare everything, hold the next PR until #1346 is merged. D1 yes (all eight envs get the prepare-write limits). D2 yes, port the async EXTUDP resolver now. D3 **one** combined PR (library patches, Safeboot, DNS, WIRE-FIX-01). D4 Option B confirmed; the restamp keeps the message id, so server dedup is unaffected. D5 yes, WIRE-FIX-01 goes into the PR (needs an upstream issue; text drafted before filing) and WIRE-BENCH-01 into wave 4.
- **Mechanics:** `/orchestrate-waves` (file ownership, one `pio` at a time, advisor before each behavioural commit), `/sync-upstream`, `/submit-pr`, `/bench`.

## Scope

| Issue | What                                                            | Fork code                                                                                                           | Missing before a PR                                                                                     |
| ----- | --------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------- |
| #1333 | DNS lookups in the lwIP tcpip thread                            | done (`9696a3ba`: `src/esp32/mc_dns.*`, AU resolver in `McTlsClient.cpp`, APRS-IS, gateway)                         | EXTUDP caller depends on the fork's async resolver (`04f475a4`); decision D2; bench                     |
| #1330 | NimBLE-Arduino 2.2.3 patches                                    | done (`6bbca7a2`, `9696a3ba`, `tools/nimble_patch.py`, 300 B attributes F3 `71705b36`)                              | 8 envs lack the prepare-write limits (NIMBLE-PREP-VARIANTS-01), decision D1; bench with the phone       |
| #1331 | arduino-esp32 2.0.17 patches AE-01..03                          | done (`tools/arduino_esp32_patch.py`, AE-01 v2 `03a30cac`), benched 2026-11-24/25                                   | port only                                                                                               |
| #1332 | mDNS and DHCP server backports, DHCP MTU floor                  | done (`src/esp32/idf_override/`, about 8,000 vendored lines; `lwip_mtu_guard.*`, `tools/lwip_wrap.py`)              | bench of softAP DHCP and mDNS (never run)                                                               |
| #1335 | RAK13800-W5100S socket index guards (ETH-07)                    | done (`tools/w5100s_patch.py`)                                                                                      | bench on DK5EN-90                                                                                       |
| #1336 | Safeboot on ESP32Async/ESPAsyncWebServer 3.12.1, AsyncTCP 3.6.1 | done (4 lines in `platformio.ini`)                                                                                  | bench: Safeboot upload on classic and S3, abort, second upload; rebuilt `safeboot*.bin`                 |
| #1309 | Safeboot rest: SB-06, gzip upload page, drop staged image       | done (`d1ec388e`, `87e3bcd9`; SB-06 gate entangled with `afaa2f40` in `src/safeboot/ElegantOTA.cpp`, `app_check.h`) | untangle for the port; bench of gzip page and staged drop                                               |
| #1340 | `{CET}` restamp before LoRa TX (Option B, decided 2026-11-26)   | none; concept `docs/concept-cet-restamp-01-20261116.md`                                                             | implementation, server dedup check of a restamped copy (decision D4), field time                        |
| #1311 | Relayed ACKs wait 6-25 s (ACK-AGE-01, CSMA-01/03/05, IDEE-04)   | code in the fork, parameters not final                                                                              | load run, nRF52 bench, 24 h soak; operator gate: PR not before 2027-01-29. Outside this campaign's PRs. |

## Wave 6 result (2026-12-02, fork fixes ported to the PR branch, held)

- Operator 2026-12-02: port everything since the branch was cut; EU→EU8 goes into the upstream PR (yes); `{CET}`
  restamp #1340 now (yes). Still no push, no `gh pr create` before #1346 is merged.
- Five local commits on `pr/libs-safeboot-dns-wire` after `c3188a65`: `b647b275` `{CET}` restamp (fork `6779699d` +
  latency of `933878eb`; local FCS byte sum instead of the fork-only `aprs_path_scan.h`), `63725198` UK CR / EA
  preamble / EU→EU8 (`b426a5c1`), `4d392559` BLE-FB-01 (`2bb60493`), `6d54fcce` web cards, pins, nav and cog
  (`833659da` + `c812e752`, `web_assets.h` regenerated), `a864e78d` guard and webhost removal (`5ac4f1f5`, by hand:
  upstream has the older request path). Not ported: `94ade18e` (release stamp), fork tests and docs.
- Checks: fork jsdom GUI tests (theme, cards, pins, look) pass against the PR tree; all 31 app envs build (15 min);
  markers in Heltec V3, T-Beam, T-Deck Plus, E22, RAK4631, T114, T-Echo images (`[CET];restamp`, `BLEDS`, no
  "Public web host", no guard strings). Safeboot images unchanged (no `src/safeboot/` change). PR text updated
  (sections 1.9, 1.10, 2.2-2.4, 3 EU→EU8), 65 files, +12320 / -4314.
- Build trap: the PIO download host answered 403; the Safeboot envs (Tasmota platform) overwrite the 6.13 framework
  and tools in the shared package store, so app envs were built with a separate store
  (`PLATFORMIO_PACKAGES_DIR=~/.platformio/packages-meshcom`, packages restored from the download cache by SHA-256).

## Wave 5 result (2026-12-01, branch built, held)

- Operator 2026-12-01: build the combined PR branch locally, **no push**, no `gh pr create` until #1346 is merged. The
  BLE scan-response fix (`348e90d1`) is in scope. `{CET}` restamp #1340 stays out (field time).
- Worktree `../MeshCom-PR-upnext`, branch `pr/libs-safeboot-dns-wire`, pinned to `upstream/dev` `99111908`.
- Overlap with #1346 (hand-port by hunk, rebase after its merge): `src/esp32/esp32_main.cpp`,
  `src/esp32/mc_tls/McTlsClient.cpp`, `src/extudp_functions.cpp`, `src/aprs_functions.cpp`.
- Writers (no git, no pio), disjoint: A libs (#1331/#1335/#1330/#1332: `tools/*_patch.py`, `tools/lwip_wrap.py`,
  `src/esp32/idf_override/`, `src/esp32/lwip_mtu_guard.*`, NimBLE hunks of `esp32_main.cpp`), B Safeboot
  (#1309/#1336: `src/safeboot/`), C DNS (#1333: `mc_dns.*`, `aprs_is_client.cpp`, `McTlsClient.*`,
  `extudp_functions.cpp`, `udp_functions.*`, `gateway_service_esp32.cpp`), D WIRE-FIX-01 (`lora_functions.cpp`,
  `udp_frame_esp32.cpp`, `udp_frame_nrf52.cpp`, `loop_functions.cpp`, `aprs_functions.*`, `configuration_default.h`).
  Orchestrator: `platformio.ini`, `variants/*/platformio.ini`, BLE scan response in `esp32_main.cpp`, Safeboot
  binaries, commits per issue, gate.

- **Result:** ten local commits, all 33 default envs build, `safeboot*.bin` rebuilt, Opus advisor approved after the
  static onWrite item was ported (squashed into the #1330 commit). Not pushed. Host suites over the PR tree not run yet.
  Next steps: RESUME "Now (2026-12-01)".
- **WIRE-FIX-01 upstream issue: filed as [#1348](https://github.com/icssw-org/MeshCom-Firmware/issues/1348) (2026-12-02, operator yes, assigned DK5EN). Draft was:** title "Relays and gateway cut or drop 254-byte
  LoRa frames; app-offline marker never reaches the phone". Problem: a relay or gateway re-encodes a full-size frame
  and cuts the payload; a sender accepts a text that is cut at the first relay; the BLE copy of a server frame sets
  max_hop bit 5, which the encoder ignores. Fix: relays forward frames up to 254 bytes unchanged and skip a frame that
  no longer fits; the sender rejects a text when frame plus 10 bytes per hop exceeds the budget, with a visible error;
  the BLE copy sets the app-offline flag only while no phone is connected.

## Wave 1 result: port map (2026-12-01, against `upstream/dev` `99111908`)

- **Library patches:** new upstream: `tools/arduino_esp32_patch.py` (wired `platformio.ini:163`), `tools/lwip_wrap.py` (:164),
  `src/esp32/idf_override/*`, `src/esp32/lwip_mtu_guard.*`, `src/esp32/mc_dns.*`; diff-port: `tools/nimble_patch.py` (:161),
  `tools/w5100s_patch.py` (:162). NimBLE flags `[esp32]` :2153-2160 plus the eight extra envs (D1). NimBLE lifecycle
  hunks in `src/esp32/esp32_main.cpp` (:492-640, :714) are picked by hunk (fork-heavy file). Not ported with them:
  `fw_update_net.cpp`, `fw_tls_*.h`, `fw_update_assets.h`, `net_console*`, `ext_queue_core.h` (also in `9696a3ba`).
  Do not port: the `MESHCOM_DHCPS_HOST_TEST` seam comment in the README, the `instrument_probe` remark in the AE patch.
  Test fix-up: `tools/tests/test_w5100s_patch.py` reads fork-only AppLink files.
- **Safeboot #1309:** `d1ec388e` (`app_check.h`, identity check), `87e3bcd9` (gzip page, `fwStageDrop` on web upload),
  SB-06 hunks of `afaa2f40` only (`ElegantOTA.cpp` verify gate, `checkAppImageHead`, `main.cpp` boot pointer and slot
  erase); its LAST-PONG-01 and `--info` battery hunks stay out. Tests `test_safeboot_state` (SB-06 blocks). #1336: four
  `lib_deps` lines in both Safeboot envs. Root `safeboot.bin`/`safeboot-s3.bin` rebuilt from the PR tree.
- **DNS #1333:** four upstream call sites (`aprs_is_client.cpp:321`, `McTlsClient.cpp:120`, `extudp_functions.cpp:232`,
  `udp_functions.cpp:578`) go through `mcDnsGethostbyname`; async EXTUDP resolver from `04f475a4` with
  `wifiDnsRefreshServer`/`s_dnsKeepOld` (D2). No host test exists for the resolver state machine (gap).
- **WIRE-FIX-01:** commits `ab942c05`, `402e28ce`, `6ce07aa5`, `9cd95435`. Upstream still has two UDP handlers
  (`src/esp32/udp_frame_esp32.cpp`, `src/nrf52/udp_frame_nrf52.cpp`): the gateway skip and WIRE-05 land in both.
  Port `test_wire_golden` first and pin upstream's unfixed bytes, then the fixes. Needs `aprsFrameFits()`,
  `MC_HOP_PATH_RESERVE`, `repo_file.h`. Upstream issue still to file (text with the operator before filing).
- **#1340:** one hook at the `lora_tx_buffer` copy in `src/lora_functions.cpp` (shared by ESP32 and nRF52), FCS by
  `aprsFcsSum` (`src/aprs_path_scan.h:105`), payload fixed width; the rank gate is NTP or GPS-with-fix only
  (`cetClockTrusted` also accepts RTC, so not that helper).

## Wave 3 result (2026-12-01, done)

- **3B (D1):** `497e73f6`, prepare-write limits in all eight NimBLE envs outside `[esp32]`; golden ini baseline updated.
- **3A (#1340):** `{CET}` TX restamp, Option B, committed after the gate and three Opus advisor rounds. Round 1: the
  time came from the whole-second clock (0-2 s late). Round 2 (operator: make NTP and GPS precise now): NTP ms anchor
  from the reply fraction plus rtt/2, GPS stamp at sentence completion. Round 3: rtt capped at 200 ms (harvest delay),
  earliest-arrival GPS filter (15 s windows), RAK `getGPS()` feeds the stamp, `[CET];restamp;skip;nosrc` line. Final
  round: late or duplicate NTP replies never refresh the anchor; a GPS backward step over 3 s resets the filter.
  APPROVED. Host suite `test_cet_restamp` 28 cases; gate `--changed` PASS (4,536 Unity cases); builds Heltec V3,
  T-Beam, RAK4631, T-Deck Pro green, `[CET];restamp` string in every image.
- **Open for wave 4:** `GPS_NMEA_LATENCY_MS` is 0 until measured (DK5EN-92 with a fix); `clock_drift.py` exit
  criterion `|delta|` under 0.5 s on 5 beacons.

## Wave 4 result (2026-12-01, bench done)

Summary file `tools/bench/runs/harness/w4-bench-20261201.summary`. Test images `6779699d` + `--cetsrc` probe on all four nodes.

| Item                 | Result                                                                                                                                      |
| -------------------- | ------------------------------------------------------------------------------------------------------------------------------------------- |
| #1333 DNS            | EXTUDP by host name PASS, AU check over DNS/TLS PASS; APRS-IS login not run (public network)                                                |
| #1335 W5100S         | cable pull on DK5EN-90, link and server back, 0 resets, 35 min PASS                                                                         |
| #1330 NimBLE         | phone long write PASS (T-Deck Plus); BLE pause/resume without phone PASS; with phone: pause skipped, AU refused `lowheap_phone` (by design) |
| #1309/#1336 Safeboot | gzip page, new web lib, SB-06 wrong-chip refusal, kill50 (20/20) PASS on classic and S3; staged-image drop not run                          |
| #1332 softAP         | lease and `dk5en-1.local` from the iPhone PASS; renewal not run (120 min lease)                                                             |
| #1340 `{CET}`        | restamp on air PASS; `GPS_NMEA_LATENCY_MS` = 90 ms (measured)                                                                               |
| WIRE-BENCH-01        | sender reserve unreachable with 8-char calls (by design); relay parts not run                                                               |

Findings: BLE-IOS-HELTEC-01: the iOS app showed a cached callsign; fixed in firmware `348e90d1` (operator yes): the short advert carries the callsign as manufacturer data in the scan response, iPhone confirmed. Candidate for the combined PR (operator to decide). Own error: one `--sendpos` broadcast at 2 dBm.
Next: wave 5 (PR worktree, one combined PR), held until #1346 is merged.

## Waves

| Wave | Content                                                                                                                                                                                                                                         | Who                                                                              | Wall-clock, cost (estimate)                                        |
| ---- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------- | ------------------------------------------------------------------ |
| 0    | Sync after #1346: `/sync-upstream` (merge path, our paths keep the fork side, tree unchanged afterwards), full gate `--stage 1,2`, remove worktree and branch `pr/hardening-small-fixes` local and on origin                                    | orchestrator alone                                                               | 30-45 min, about $5                                                |
| 1    | Recon on the new `upstream/dev`, read-only, parallel: (a) port map library patches, (b) port map #1309 and the `afaa2f40` untangle, (c) port map #1333 with and without the async resolver, (d) #1340 hook points and the server dedup question | 4 `scout`, Haiku, medium                                                         | 15 min, under $2                                                   |
| 2    | Operator decisions D1-D4 (below)                                                                                                                                                                                                                | operator                                                                         | -                                                                  |
| 3    | Fork code: (A) #1340 restamp helper, TX hook, host tests, red before; (B) NIMBLE-PREP-VARIANTS-01 flags per D1. Gate `--changed`, advisor on A                                                                                                  | A: 1 `implementer` Sonnet medium; B: orchestrator (a few ini lines)              | 40 min, about $10                                                  |
| 4    | FORMAL01-BENCH, one hardware wave, serialized (see bench list)                                                                                                                                                                                  | orchestrator; operator for the phone, buttons and Safeboot upload in the browser | 2-3 h, about $15                                                   |
| 5    | PR branches, one worktree each, pinned to the `upstream/dev` SHA: port by implementers in parallel (no `pio` inside), builds, overlay host tests and PR-image bench serialized at the gate; advisor per PR diff; `/submit-pr` Steps 6-8         | 2 `implementer` Sonnet medium (one per PR), orchestrator, Opus advisor           | per PR 1.5-2 h (33-env build alone about 27 min), about $15 per PR |
| 6    | #1340 PR after field time; #1311 after its soak (from 2027-01-29)                                                                                                                                                                               | later                                                                            | -                                                                  |

## Proposed PR cut

- **PR A, library patches:** #1331, #1335, #1336, #1330, #1332. Build pre-scripts under `tools/` plus their `extra_scripts` lines, the vendored `idf_override/` sources, `lwip_mtu_guard`. Large but mechanical; each patch is version-gated and a no-op without its library.
- **PR B, Safeboot and DNS:** #1309 rest and #1333 (scope per D2). Needs rebuilt `safeboot.bin` and `safeboot-s3.bin`.
- **PR C, `{CET}` restamp:** #1340, after field time on the fork.
- #1311 stays separate (2027).

## File ownership

| Wave, task      | Exclusive files                                                                                                                                                               | Notes                                                                                         |
| --------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------- |
| 0 sync          | whole tree                                                                                                                                                                    | orchestrator only, no agents                                                                  |
| 1 scouts        | none (read-only)                                                                                                                                                              | unlimited parallel                                                                            |
| 3A #1340        | new `src/cet_restamp.h`, new `test/test_cet_restamp/`, the TX hook hunk in `src/lora_functions.cpp`                                                                           | `platformio.ini` env block, suite inventory and golden ini baseline: orchestrator at the gate |
| 3B NimBLE flags | `variants/t_deck_pro/`, `t5_epaper/`, `vision-master-e213/`, `vision-master-e290/`, `wireless-paper/` `platformio.ini`; `[env:esp32-external-radio]` in root `platformio.ini` | orchestrator itself (hotspot file)                                                            |
| 5 PR A port     | worktree `../MeshCom-PR-libs` only                                                                                                                                            | no `pio`; builds at the gate                                                                  |
| 5 PR B port     | worktree `../MeshCom-PR-safeboot` only                                                                                                                                        | no `pio`; Safeboot binaries rebuilt by the orchestrator                                       |

Shared resources: one `pio` process at a time (global package store, `test/golden/selftest.sh`); every bench node and serial port is a gate step; DK5EN-98 is not used.

## Wave 4 bench list (FORMAL01-BENCH)

- **NimBLE (#1330):** phone long write of 300 B and BLE pause/resume around an Auto Update check on Heltec V3 and T-Deck Plus (MTU at least 155). Operator's phone.
- **Safeboot (#1336, #1309):** multipart upload on T-Beam (classic) and Heltec V3 (S3), one aborted upload, then a second one; gzip page loads; a non-app file is refused (SB-06); a staged image is dropped on web upload.
- **softAP DHCP and mDNS (#1332):** a node in AP mode hands out a lease to the Mac and a phone; `dk5en-NN.local` resolves; lease renewal after 10 min.
- **W5100S (#1335):** DK5EN-90 Ethernet gateway, cable pull and replug, 30 min run, server connected.
- **DNS (#1333):** AU check, APRS-IS login and EXTUDP to a DNS name on Heltec V3 and T-Beam; no task watchdog during a slow resolver.
- **`{CET}` restamp (#1340):** `tools/bench/clock_drift.py` on two nodes, one with NTP; age of the beacon at the receiver before and after.

## Decisions for the operator (wave 2)

- **D1 NimBLE on the eight extra envs:** give `t_deck_pro`, `t5_epaper`, `vision-master-e213`/`-preview`, `vision-master-e290`/`-otp`, `wireless-paper` and `esp32-external-radio` the two prepare-write limits (recommended), or list them as not covered in PR A.
- **D2 #1333 scope:** port the fork's async EXTUDP resolver with it, which closes the issue but adds about 110 lines (`04f475a4`) and its own bench step; or leave EXTUDP out and only reference #1333.
- **D3 PR cut:** PR A and PR B as above (recommended), or one combined PR.
- **D4 #1340:** confirm Option B is unchanged and who checks the server side (does the server dedup a restamped copy).

## Acceptance per wave

- **Wave 0:** `git diff upstream/dev fork-dev -- <the 19 PR paths>` shows only fork-only lines; gate `--stage 1,2` green; worktree and branch gone.
- **Wave 3:** every new test red on the old code, green after; gate `--changed` green; advisor APPROVED for 3A.
- **Wave 4:** every bench item has a dated result or is listed as not run, with the reason.
- **Wave 5:** per PR: all 33 default envs build, overlay host tests with every out-of-scope failure listed, PR-image bench, advisor APPROVED, operator `yes` before `gh pr create`.

## Closed 2026-12-03

- #1349 merged upstream (`8751fa99`), synced into `fork-dev` by merge `30eb5862` (fork side kept, tree unchanged). Branch `pr/libs-safeboot-dns-wire` deleted locally and on origin; worktree `../MeshCom-PR-upnext` detached.
