# RESUME -- pick up here

**Resume here (2026-12-05, late): release `v4.40a.12.05` is out (Latest, 69 assets, web flasher live). Upstream PR #1386 (`pr/bulk-20261205`, one commit `e5f21e43`, worktree `../MeshCom-pr-bulk`) is open with 30 closing issues; next: maintainer review, then `/sync-upstream` after the merge. Earlier today: campaign BULK-PR-01 phase A done (waves A0-A4, N1-N7 on `fork-dev`, pushed `cbc2e687`). Next: wave A5, a fork test release for SP2ONG, waits for the operator's next fork firmware release; then phase B (the large upstream PR). Last release: `v4.40a.12.03` (2026-12-03, Latest).** Release plan and working checklist: operator's Desktop `upstream-releaseplan-20261205.html` (Fassung 18); BULK-PR-01 checklist: Desktop `bulk-pr-01-checkliste-20261205.html`. Active campaigns:
[campaign-bulk-pr-01-20261205.md](campaign-bulk-pr-01-20261205.md),
[campaign-ota-lowheap-01-20261122.md](campaign-ota-lowheap-01-20261122.md),
[campaign-release-train-20261115.md](campaign-release-train-20261115.md) (waves).

## Release v4.40a.12.05 (2026-12-05)

- Tag on `938dcb07`, CI built and published 69 assets (Latest); 28 `.autoupdate` re-inflate byte-exact; web flasher
  live with `--keep 1` (12.03 folder pruned), 31 boards checked over HTTPS.
- Contents: BULK-PR-01 phase A (N1-N7), AppLink v1.1, LIVE-HAZ-01 with LIVE-FU-02. Gate 4,990 Unity, 2,376 pytest.
- Idle heap on the T-Beam CI image (fresh boot, after the tag): 61,724 B, -2,292 B against the baseline, pass; 1,532 B below 11.28. Not run: buzzer sound.
- Local build trap: the PlatformIO esptool package flips between the platformio (2.41100) and tasmota (5.1.2)
  versions per platform and reinstalls from PyPI each time; a stalled proxy on pypi.org breaks every ESP32 build.
- Upstream issues #1380-#1385 filed for LIVE-HAZ-01 and AppLink (no reference to #1276).

## Campaign AppLink wishlist (2026-12-05): done

- App wishlist implemented as AppLink contract v1.1 (all additive): status in `SW` and an `AL` JSON, `SW` resent
  on IP change, mDNS service `_meshcom._tcp`, `bye` with reasons and `back`, 4409 with `by`, lockout per IP plus
  global cap, `caps` and `boot` in `ok`, TCP keepalive (ESP32), resume (numbered data frames, replay from the
  message ring). Dropped by the operator: exclusive mode, separate AppLink password.
- Commits `8b2ef2b6` (W1), `aa604214` (W2); full gate and bench (`bench-20261205-applink-wish.summary`): with
  resume a half-dead link loses 0 of 2 DMs, without 2 of 2.
- Next: contract v1.1 to the app maintainer (operator), upstream PR later. Details and open nits:
  [campaign-applink-wish-20261205.md](campaign-applink-wish-20261205.md).

## Campaign BULK-PR-01 (2026-12-05): one large upstream PR, phase A done

- **Start here:** [campaign-bulk-pr-01-20261205.md](campaign-bulk-pr-01-20261205.md): operator decisions 1-21, plan
  table, wave plan A0-A5 (new features on `fork-dev`) and B0-B5 (PR branch from `upstream/dev`, one commit per topic
  with `Closes #NNNN`). Port map: [bulk-pr-port-map-20261205.md](bulk-pr-port-map-20261205.md). Operator checklist:
  Desktop `bulk-pr-01-checkliste-20261205.html`, tick after every wave.
- **Done:** SPECTRUM-CONSOLE-01 and FORMAL01-GAPS (`83a251c0`). Wave A0 (2026-12-05): `upstream/dev` `ea60d082` merged
  (`7c3cab7c`), lab gateway setter behind `INSTRUMENT_ENABLED` (`ecd22caf`), `--changed` pytest selection fixed
  (`5662c69f`); full gate PASS. Wave A1 done: six pure headers with native suites (not wired yet).
  Waves A2, A3a, A3b, A3c done: N1-N7 wired into the firmware, full gate and phase A review done. Wave A4 (bench)
  done: KISS, EXTUDP, SN2, relay penalty and beeper console checked on the bench; hardware-only items deferred to A5.
  Operator 2026-12-05: the beeper bench item counts as done (all console checks ran); hearing, sleep current and
  cold boot go with A5. Backlog: N1-N7 rows moved to "Upstream PR", four rows closed
  ([archive/backlog-closed-20261205.md](archive/backlog-closed-20261205.md)).
  **Next: wave A5 (fork test release for SP2ONG), waits for the operator's next fork firmware release.**
- **Upstream issues filed** 2026-12-05: #1356-#1378 (assigned to DK5EN), numbers in the port map.
- **Stops for the operator:** tag push of the SP2ONG test release (A5) and `gh pr create`
  (phase B), any work on DK5EN-98.

## LIVE-HAZ-01 closed 2026-12-05: 18 of 19 live hazards fixed

- **Done:** campaign [campaign-live-haz-01-20261205.md](campaign-live-haz-01-20261205.md), commits `2bac29d4` (W1
  building blocks), `a639fb76` (W2 point fixes and AppLink A1-A3), `a763b73b` (W3 save failure line, build-year clock
  floor, replay hint A4), `3b5107c1` (W4 `sscanf` sweep, LIVE-11 detector), W7 review fixes (UTC offset range, RTC write gate, web send
  keeps a pending phone text). Bench on DK5EN-1/-90/-92 green; review verdict in
  [archive/live-haz-01-fable-verdict.md](archive/live-haz-01-fable-verdict.md).
- **W8:** BLE PIN bypass closed (frames before the PIN hello are dropped), start date only from a real clock
  source, APRS 0/0 from garbage rejected, AppLink slot fairness. Bench DK5EN-1/-90/-92 green.
- **Open:** LIVE-06 I2C as `LIVE-I2C-01`; `LIVE-FU-03` (hardening, census leads,
  upstream port).
- **Archived:** the evidence base of the audit checklist extension, 6,572 defect rows and 687 failure patterns from
  the fork's history ([audit/research-20261205/](audit/research-20261205/README.md)). The checklist itself stays
  outside the repository (`../software-audit.md`, 5,761 lines).
- Independent of BULK-PR-01; no firmware, test or tool file changed.

## After the release, 2026-12-03 (fork-dev, not released yet)

- **WIFI-TXP-01** (2026-12-04, upstream issue #1353): WiFi TX power default 60 was sent to ESP-IDF as -16 and
  rejected silently. Default now 15 dBm, stored values migrated on load and written back, apply argument clamped,
  error logged. Full host gate PASS. Upstream PR #1355 (`pr/wifi-txpower`, worktree `../MeshCom-PR-next`) open; fork-dev carries its exact lines (comments aligned). Upstream #1350 (DH1FR) merged into fork-dev 2026-12-04, gate PASS.
- **SPECTRUM-AUTO-01** (2026-12-05): the "Scan now" button latches (up to 10 back-to-back scans, second click
  stops), browser only (`mc.js`). Test `tools/webgui_specauto_test.js`. DK5EN-98 flashed OTA (operator OK).
- **SPECTRUM-AUTOSCALE-01** (2026-12-05): the spectrum RSSI axis scales to the measured power bins +-10 dB
  (clamped to -9..-141 dBm) instead of the fixed -11..-139 dBm. Fork only (`src/spectral_sweep.h`). Opus advisor
  APPROVED, `--changed` gate PASS. DK5EN-98 flashed OTA (operator OK); operator verifies.
- **Upstream synced:** merge `30eb5862` takes #1349 (`pr/libs-safeboot-dns-wire`, merged upstream as `8751fa99`
  without review changes). All 27 conflicting paths keep the fork-dev side; the merge tree equals the pre-merge tree
  (no firmware change, so no gate rerun). Cleanup: branch `pr/libs-safeboot-dns-wire` deleted locally and on origin,
  worktree `../MeshCom-PR-upnext` detached at `upstream/dev` (kept as the slot for the next PR), PR body files of
  #1346 and #1349 removed from `../`. Upstream holds a tag `v4.40a.11.22` that differs from the fork's (fetch
  rejects it); no `v4.40a.12.*` tag upstream, so the next fork tag has no clash.
- **WEB-A11Y-02** (`b503940f`): disabled buttons without opacity, `--mcmute` text and dashed border; the Auto Update
  progress button goes from 1.33:1 to 6.17:1 (light) and from 1.58:1 to 6.74:1 (dark).
- **WEB-NBR-SCROLL-01** (`2e295b9e`): `nbrFit()` in `mc.js` turns sideways scrolling of the neighbour matrix off when it
  fits (Safari with classic scroll bars drew a bar under a small matrix). Confirmed by the operator in Safari on
  DK5EN-14 and DK5EN-92.
- **Flashed OTA:** DK5EN-98 production image of `2e295b9e` (operator OK, reports `running local` until the next
  release), DK5EN-14 and DK5EN-92 INSTRUMENT images of `2e295b9e`. Both fixes go into the next fork release.

## Released 2026-12-03: `v4.40a.12.03`

- **Shipped:** tag `v4.40a.12.03` on `99f4cb84`, CI run 47076405106, 69 assets, Latest; 28 `.autoupdate` re-inflate
  byte-exact, tag string and field commands checked. Web flasher on Pages offers only 12.03 (12.02 pruned), `check`
  31 boards, 0 mismatches; Pages card and PR history updated; `safeboot*.bin` from the release committed.
- **Content:** WEB-GUARD-OFF-01, WEB-NAV-04, TBEAM1W-PWR-02, TBEAM1W-UVLO-01, SENS-06, upstream #1322 and #1347.
- **Gate:** `--stage 1,2` PASS (4,593 Unity, 2,346 pytest); 33 of 33 envs built locally with the tag.
- **Not done:** idle-heap step (DK5EN-92 not on the LAN, no bench board on USB); nothing benched for this release.
- **Proxy:** single PlatformIO downloads work with the CA bundle, but a full build still loses about one package
  download per run (`HTTPClientError`, different package each time). Bug report for the proxy agent:
  operator's Desktop `bug-proxy-pio-httpclienterror-20261203.md`. Workaround: build env by env with retry.

## Done on 2026-12-03 morning (steps 1 and 2 below)

- **Upstream synced:** merge `09d81d10` takes #1347 (DH1FR, T114 piezo beeper, `--beep`, new persist-only
  `node_beep`); conflict in `src/settings_schema.h`, both rows kept. Fork follow-ups in the merge: `--persiststat`
  prints `beep`, `variant-macros.txt` regenerated (PIN_BEEPER/PIN_BEEPER2), BEEP reviewed public in `test_ext_reg`,
  SN1 budget test takes out the T114-only BEEP (T114 worst case 242, ESP32 252 unchanged). Gate `--stage 1,2` PASS
  (4,593 Unity, 2,346 pytest), V3, RAK4631, T114 build. `fork-dev` not pushed yet.
- **Upstream PR #1349 opened** (https://github.com/icssw-org/MeshCom-Firmware/pull/1349): `pr/libs-safeboot-dns-wire`
  rebased onto `upstream/dev` `d87b34ff` without conflicts (15 commits, range-diff all identical), pushed with
  lease at `c8b37358`. 33 of 33 app envs build (`esp32-external-radio` needs its overlay, as in `dev`); markers
  checked on seven images. Next: maintainer review; after merge `/sync-upstream` (merge path), then remove worktree
  `../MeshCom-PR-upnext` and the branch.
- **Left:** release `v4.40a.12.03` (step 3; needs the proxy fix for the Safeboot envs).

## Done on 2026-12-02 evening (steps 1 and 2 below)

- **Upstream synced:** merge `dd856b3a` (#1346 unchanged, fork side kept in its 13 conflicting paths; #1322 T114
  position list merged clean). Gate `--stage 1,2` PASS (4,547 Unity, 2,342 pytest). Worktree `../MeshCom-PR-next`
  and branch `pr/hardening-small-fixes` removed (local and origin).
- **PR branch rebased** onto `upstream/dev` `e95d18f8` without conflicts, 15 commits, force-pushed to origin
  (`f25bcefe`; old state kept in local branch `backup/pr-upnext-pre-rebase-20261202`). 31 app envs build, markers
  checked. Fork host suites over the PR tree: deliberately not run (they need fork-only files); PR text says so.
- **Left:** `gh pr create` (operator yes), then release `v4.40a.12.03` (step 3; needs the proxy fix for the Safeboot
  envs).
- **Fork firmware for 12.03 committed and pushed:** TBEAM1W-PWR-02 PA cap `3f622b24`, SENS-06 CCS811 non-blocking
  `f15807db`, TBEAM1W-UVLO-01 low-battery sleep `20f945bd` plus review fixes `33f3d446` (latch survives resets,
  operator decision; fan and GPS off in sleep). Independent Opus review: no path above the cap, no sleep on USB.
  Full gate `--stage 1,2` PASS before the review fixes (4,591 Unity, 2,346 pytest); the fixes passed `--changed`
  and four board builds; the release gate reruns it in full.
- **ACK-CANCEL-01 concept** `37a654b7`: closed 2026-12-05, not implemented (operator: ACKs are never cancelled,
  BULK-PR-01 decisions 2 and 13); the six questions in its section 8 are void.
- **Pushed:** `fork-dev` at `0af16437` is on origin (2026-12-02 evening).

## Tomorrow (2026-12-03): sync, upstream PR, release

**Build environment first (blocker found 2026-12-02):** PlatformIO cannot download packages through the operator's
proxy (192.168.68.68:3128 on osiris intercepts TLS; PlatformIO's certifi bundle does not trust the "Caddy Local
Authority" root, error `CERTIFICATE_VERIFY_FAILED`, shown by pio only as `HTTPClientError`). Check:
`PLATFORMIO_PACKAGES_DIR=/tmp/pio-dltest-57561 pio pkg install -g -t "platformio/tool-esptoolpy@~2.41100.0"`.
Fix (operator decides): exclude `*.platformio.org`, `github.com`, `release-assets.githubusercontent.com` from
interception, or give pio a CA bundle with the Caddy root (`SSL_CERT_FILE`/`REQUESTS_CA_BUNDLE`). Until then:
`export PLATFORMIO_PACKAGES_DIR=$HOME/.platformio/packages-meshcom` and build without the two Safeboot envs (their
Tasmota platform swaps the shared framework/tools; details in memory `pio-concurrency-and-upload-pitfalls`). A
release build needs the Safeboot envs, so the proxy must be fixed before step 3.

1. **Sync upstream into `fork-dev`** (`/sync-upstream`, merge, never rebase): 16 commits on `upstream/dev`, i.e.
   our #1346 squash (`51427ead`) and #1322 (DH1FR, T114 position list: `src/nrf52/t114_pos_list.*`,
   `loop_functions.cpp`, `onebutton_functions.cpp`). Full host gate `tools/regression.sh --stage 1,2`. Then remove
   worktree `../MeshCom-PR-next` and branch `pr/hardening-small-fixes`.
2. **Upstream PR `pr/libs-safeboot-dns-wire`** (worktree `../MeshCom-PR-upnext`, 15 commits, pushed to `origin` 2026-12-02 at `a864e78d`, no PR yet, no upstream tracking set):
   rebase onto the new `upstream/dev` (expect conflicts in `src/esp32/esp32_main.cpp`, `src/esp32/mc_tls/McTlsClient.cpp`,
   `src/extudp_functions.cpp`, `src/aprs_functions.cpp`, and from #1322 in `loop_functions.cpp`). Gate: all 33 envs
   build, `safeboot*.bin` only rebuilt if `src/safeboot/` or its libs changed, fork host suites over a copy of the PR
   tree (never run yet), fill "Getestet" in the PR text. WIRE-FIX-01 issue is filed (#1348, in the PR
   text). After the rebase: `git push --force-with-lease origin pr/libs-safeboot-dns-wire`. Operator: explicit yes for `gh pr create -R
icssw-org/MeshCom-Firmware --base dev --head DK5EN:pr/libs-safeboot-dns-wire --body-file
../pr-libs-safeboot-dns-wire-body.md`. PR text: [pr-libs-safeboot-dns-wire-body-20261201.md](pr-libs-safeboot-dns-wire-body-20261201.md)
   (EU→EU8 is section 3, flagged as a network decision for the maintainers).
3. **Release `v4.40a.12.03`** (`/release-firmware`, tag date 2026-12-03, `FLASH_VERSION` 20261203,
   `FLASH_STRUCT_VERSION` unchanged): content since 12.02 = WEB-NAV-04 (setup cog size), WEB-GUARD-OFF-01 (no web
   guard, no Public web host; Action-needed item: without a web password any page in the LAN can change settings),
   plus the upstream sync (#1322 T114 position list), plus TBEAM1W-PWR-02 (PA cap 16/18/19 by supply, no fold-back), TBEAM1W-UVLO-01 (low-battery sleep below 6.9 V, timer wake every 10 min) and SENS-06 (CCS811 no longer blocks the loop) from [tbeam1w-pa-calibration-20261202.md](tbeam1w-pa-calibration-20261202.md), fork only, not in the upstream PR; Hans (DD7MH) re-measures on 12.03. Full gate first; T-Beam idle-heap step (skipped for 12.02,
   DK5EN-92 was off the LAN); operator go for the tag push.

## Now (2026-12-02)

- **PR branch `pr/libs-safeboot-dns-wire` extended (2026-12-02, still local, held until #1346 is merged):** five more
  commits after `c3188a65`: `{CET}` restamp #1340, UK CR / EA preamble / EU→EU8, BLE-FB-01, web cards/pins/nav/cog,
  guard and webhost removal (hand port). 31 app envs build, image markers checked, PR text updated. Details:
  [campaign-upnext-01-20261128.md](campaign-upnext-01-20261128.md) wave 6. Build note: with the PIO download host
  at 403, app envs need `PLATFORMIO_PACKAGES_DIR=~/.platformio/packages-meshcom` (the Safeboot envs swap the shared
  packages).
- **Release `v4.40a.12.02`** (first tag on `94ade18e` deleted: GitHub refused the release body over 125,000 characters; history moved to `docs/release-notes-archive.md`, tag re-cut with the web fixes): EU retired to EU8 (preamble 8), EA
  own row, UK CR 4/6 on nRF52, `{CET}` restamp, WIRE-FIX-01, BLE scan-response callsign, NimBLE limits on the eight
  non-`[esp32]` envs, `--postime`/deep-sleep fixes (#1346), BLE-FB-01. Gate `--stage 1,2` PASS (4,548 Unity, 2,346
  pytest), 33/33 envs built locally. Notes: `release-notes.md`, journal `docs/release-journal.md`.
  - **Open from this release:** T-Beam idle-heap step not run (DK5EN-92 not on the LAN); EU8 frame against an
    old-firmware EU node; WIRE relay parts on air; app integration of the BLE keys.
- **WEB-GUARD-OFF-01 (on `fork-dev`, not released yet, operator decision 2026-12-02):** the web request guard is off: no Host allowlist, no Origin / Sec-Fetch-Site rule, no X-MC gate for update, GPIO and config actions (all were 403s). `--webhost`, the Public web host field and its setparam/getparam are gone; `node_webhost` stays unused in the flash layout (no `FLASH_STRUCT_VERSION` change). Kept: login session when a web password is set, the `--gpiocontrol`-chain 403, no CORS headers. `web_guard.h` keeps the pure checks (tests, `web_request.h`); `webGuardRequestApplies`/`webGuardCallAllowed` answer off/allowed for the frozen web differential. Upstream `dev` still has the guard and #1323.
- **WEB-NAV-04 (on `fork-dev`, not released yet):** the setup cog is the only `<img>` nav icon (SVG data URI without its own size); WEB-NAV-03 sized only `.nav_button>svg`, so the cog filled the whole button (54 px against 24 px) in `v4.40a.12.02`. Now `.nav_button>img` gets the same `--navicon` size; regression checks in `tools/webgui_theme_test.js`, Playwright Chromium and WebKit 24 px / 20 px. Ships with the next release (earliest `v4.40a.12.03`).
- **WEB-NAV-03 (in `v4.40a.12.02`, with WEB-CARD-01 Settings cards kept open and WEB-PINS-01 checkmark buttons on the Pins page):** nav icons were 18.9 px (60 px bar) and 13.6 px (42 px
  bar, already from 601-800 px windows) with a 15 px empty strip left, a side effect of WEB-NAV-02. Now: button fills
  the bar up to a 6 px inset, no colour border, icon fixed 24 px (20 px on phones), 42 px bar only up to 600 px.
  Measured with Playwright in Chromium and WebKit; scrollbar stays hidden (WEB-NAV-01).
- **BLE-FB-01:** the app reads back the board LED mode (`BLEDS` in SN1), the anemometer calibration (`WINDC` in S1)
  and live UV/wind values (`UVI`, `WSPD`, `WGST` in W). Benched 2026-12-02 on DK5EN-1 with the release image over
  BLE from the Mac. Brief for the app agent: [app-handoff-ble-led-wind-20261202.md](app-handoff-ble-led-wind-20261202.md).
  No upstream PR yet (operator: later). Pre-existing SN/SN1 budget overflow logged as BLE-SN-01; `--wind on` without
  a pin still stores WIND on (noted in the release notes).

## Now (2026-12-01)

- **Next upstream PR built locally, NOT pushed (2026-12-01, operator: hold until #1346 is merged):** branch
  `pr/libs-safeboot-dns-wire` in worktree `../MeshCom-PR-upnext`, ten commits on `upstream/dev` `99111908`:
  #1331 arduino-esp32 patches, #1335 W5100S, #1330 NimBLE (incl. static onWrite item), #1332 mDNS/DHCP/MTU, build
  wiring (patch scripts, NimBLE flags in 8 envs, Safeboot ESP32Async #1336), #1309 Safeboot (SB-06, gzip page, staged
  drop), #1333 DNS + async EXTUDP resolver, WIRE-FIX-01, BLE callsign in scan response, rebuilt `safeboot*.bin`.
  39+ files. All 33 default envs build (36 min). Opus advisor: approved after porting the static onWrite item.
  PR text (German): [pr-libs-safeboot-dns-wire-body-20261201.md](pr-libs-safeboot-dns-wire-body-20261201.md)
  (working copy for `gh pr create`: `../pr-libs-safeboot-dns-wire-body.md`).
  **Order when #1346 is merged:**
  1. `/sync-upstream` into `fork-dev`, full gate; remove worktree `../MeshCom-PR-next` and branch `pr/hardening-small-fixes`.
  2. Rebase `pr/libs-safeboot-dns-wire` onto the new `upstream/dev` (local branch, never pushed): expect conflicts in
     `src/esp32/esp32_main.cpp`, `src/esp32/mc_tls/McTlsClient.cpp`, `src/extudp_functions.cpp`, `src/aprs_functions.cpp`.
  3. Gate: all envs build, rebuild `safeboot*.bin`, fork host suites over a copy of the PR tree (not run yet), fill
     "Getestet" in the PR text.
  4. Operator: approve the WIRE-FIX-01 upstream issue text (draft in the campaign doc), then `git push -u origin
pr/libs-safeboot-dns-wire` and `gh pr create -R icssw-org/MeshCom-Firmware --base dev --head
DK5EN:pr/libs-safeboot-dns-wire --body-file ../pr-libs-safeboot-dns-wire-body.md` with an explicit yes.
     Release plan: Desktop `upstream-releaseplan-20261201.html` (Fassung 16, archived 2026-12-02). Channel-access items
     (ACK-AGE-01 bench, CSMA-04/02, CSMA-03) and the open bench list follow this PR as one bundle; items without own
     hardware are closed as field tests named in the next PR text.

### Earlier on 2026-12-01

- **Campaign UPNEXT-01 started (2026-12-01):** [campaign-upnext-01-20261128.md](campaign-upnext-01-20261128.md).
  Operator decisions D0-D5: prepare everything now, hold the PR until #1346 is merged; one combined PR (library
  patches #1330-#1332, #1335, #1336, Safeboot #1309, DNS #1333 with the async EXTUDP resolver, WIRE-FIX-01). Wave 1 port
  map done; wave 3: NimBLE prepare-write limits on the eight extra envs (`497e73f6`) and the `{CET}` TX restamp #1340
  (NTP ms anchor, GPS earliest-arrival stamp, RAK included; gate PASS, Opus APPROVED). Wave 4 bench done: every PR item
  passed on hardware except the not-run rows in the campaign doc; `GPS_NMEA_LATENCY_MS` = 90 ms. New finding
  BLE-IOS-HELTEC-01. Next: wave 5, the combined PR worktree, held until #1346 is merged.

## Now (2026-11-30)

- **Campaign WIRE-FIX-01 done (2026-11-30, `fork-dev`):** [campaign-wire-fix-01-20261130.md](campaign-wire-fix-01-20261130.md).
  The three LORA-BYTES-01 firmware findings are fixed: relays forward 254-byte frames unchanged (WIRE-01); relays and
  the gateway skip a frame that no longer fits instead of cutting the payload, and `sendMessage()` refuses a text over
  a 10-byte-per-hop reserve with a visible error (WIRE-02, cost 0 bytes at the default 4 hops); doc 11 matches the source
  (WIRE-03); CR comment (WIRE-04); the gateway BLE copy carries the app-offline marker when no phone is connected
  (WIRE-05). Byte identity of normal frames: `test_wire_golden`. Full gate `--stage 1,2` PASS (4,509 Unity cases). Open:
  WIRE-06 (latent nRF52 settings scale), WIRE-07 (server upload copy cut over 219 bytes), bench row WIRE-BENCH-01;
  upstream PR later via `/submit-pr` (the gateway half and WIRE-05 must go into both upstream UDP handlers).

## Now (2026-11-28)

- **Next upstream PRs planned (2026-11-28, not started):** [campaign-upnext-01-20261128.md](campaign-upnext-01-20261128.md).
  Wave 0 is `/sync-upstream` once #1346 is merged; then recon, four operator decisions (NimBLE extra envs, #1333 scope, PR cut,
  #1340 server side), #1340 code, the FORMAL01-BENCH hardware wave, and PR A (library patches #1330-#1332, #1335, #1336) and
  PR B (#1309 rest, #1333). #1340 after field time, #1311 from 2027-01-29.

- **Upstream PR [#1346](https://github.com/icssw-org/MeshCom-Firmware/pull/1346) opened (2026-11-28), branch `pr/hardening-small-fixes`
  (worktree `../MeshCom-PR-next`):** nine commits closing #1327, #1334, #1337, #1338, #1339, #1341, #1342; 19 files, +445/-40,
  `platformio.ini` unchanged. Gate: all 33 default envs build; fork suites against the PR source 1,171/1,178 (the 7 failing suites
  cover fork-only code). Bench with the PR image: V3 gateway AU TLS check, console slot takeover (1 s refused, 4 s taken over),
  EXTUDP two 15-text bursts to 9999 (every received text exactly once, no ring full; losses were the sender's TX buffer),
  T-Beam AU TLS check, RAK Ethernet gateway up. Nodes restored to 11.28 afterwards. Left out: #1333 (needs time and testing),
  library patches #1330-#1332, #1335, #1336 (own PR later). After the merge: `/sync-upstream`, remove worktree and branch.

- **Fixes for upstream #1327 and #1341 on `fork-dev` (2026-11-28), for the next upstream PR:** with GPS on but no position the
  position interval falls back to `--postime` (`src/gps_interval.h`, ESP32 one site, nRF52 two sites; before: always 1800 s).
  Deep sleep wake pin gets the pull-up also with `--button off` (SLEEP-PULLUP-01). Tests `native_gps_interval`,
  `native_sleep_wake_pull` (source pins red before). Bench DK5EN-1: release image `--postime 300 --gps on` -> RATE 1800,
  fixed build -> RATE 300; deep sleep with button off stayed asleep 60 s, PRG woke it. Gate `--changed` PASS (4,495 cases).
  DK5EN-1 runs this local build (settings restored); its AU channel is `prod`.

- **Released `v4.40a.11.28` (2026-11-28, Latest, 69 assets) on `fork-dev` `431342f0`:** `v4.40a.11.27` plus the spectrum scan fix
  (SPECTRUM-TDECKPLUS-01, `62a9d5eb`), `FLASH_VERSION` 20261128. Gate stage 1,2 PASS (4,486 Unity cases); T-Beam idle heap 63,256 B (-760 B,
  within the 3,072 B tolerance). CI run about 69 min; 69 assets, names as 11.27, 28 `.autoupdate` re-inflate byte-exact, tag string and
  field-command scan as expected; Safeboot assets byte-identical to 11.27. Auto Update from the web GUI in Chrome on DK5EN-14 (T-Deck
  Plus, channel `dev`): Check now found 11.28, Download about 40 s and verified, Install now rebooted into `v4.40a.11.28` (CI build
  11:53:57), afterwards "available none". Web flasher on 11.28 only, Pages start page and PR history on 11.28 (the start page card
  had stayed on 11.25 through the 11.27 sync; now current).

- **Spectrum scan fixed after `v4.40a.11.27`, released in `v4.40a.11.28` (SPECTRUM-TDECKPLUS-01, 2026-11-28):** the poll read the status right after the scan
  start, which stalls the patched scan; it now waits 10 ms before every read. Bench: DK5EN-1 (Heltec V3) and DK5EN-14 (T-Deck
  Plus) scan in 1.9 s, TX/RX fine after.

- **Released `v4.40a.11.27` (2026-11-28, tag dated 2026-11-27 by the operator, Latest, 69 assets) on `fork-dev` `fe057645`:** FORMAL-02
  (web server B1-B11 and D14, B8/B9, WEB-GUARD-DASH-01, `--webhost` #1323, #1324, hold memory only on gateways, one UDP receive
  handler, BLE-QDROP-01/BLE-STALE-01, NimBLE F1/F2/F3/F6/F10, parsers) plus upstream #1345 (`TT` test server, merged `dc9dbc6d`;
  `test_gw_servers` extended). Gate stage 1,2 PASS (4,485 Unity cases, 1,857 pytest); T-Beam idle heap 64,076 B (+60 B,
  TBEAM-IDLEHEAP-01 closed: the soak figure came from web requests); all 28 `.autoupdate` re-inflate byte-exact; field-command
  scan as expected; web flasher on 11.27 only (31 boards, 0 mismatches), Pages synced. Safeboot assets +128/+112 B against 11.25
  (same size from a local build of the commit; strings unchanged), committed to the repo root. Flashed from the release assets:
  DK5EN-14, -92, -1 (OTA), DK5EN-90 (DFU), DK5EN-98 (OTA, operator OK; identity checked by hand after the flash because
  `identity_guard.py` has no fleet entry for -98). After the release: the spectrum scan also times out on DK5EN-1 (Heltec V3).
  The CI run took about 54 min.

- **FORMAL-02 wave 10 (2026-11-28, campaign done):** web checks on DK5EN-14/-92/-90 and the gateway DK5EN-98 (B1/B2/B8/B9,
  `tools/bench/runs/harness/w10-webcheck-*.summary`), then a 9.4 h soak of all four on `3a60b512`
  (`tools/bench/runs/harness/w10-soak-20261128.summary`): no reboot, gateway hold never failed, BLE with F3 connected all
  night (`con=1 dis=0`, no errors), overnight AU check on the three ESP32 nodes without an allocation failure, the
  operator's greetings from the phone went BLE -> UDP + LoRa with every DM acknowledged. Found: T-Beam STAT heap about
  7 kB below the 11.25 release gate (TBEAM-IDLEHEAP-01, not yet a gate measurement); T-Deck Plus scan never completes
  (SPECTRUM-TDECKPLUS-01).

- **FORMAL-02 wave 9 (2026-11-27):** the gateway outage hold store moved to the heap, allocated only on the first
  gateway pass (`3c341d78`): static RAM -6,136 B on S3 boards and RAK4631, -1,016 B on classic ESP32. NimBLE F3
  (attribute values pre-allocated at 300 B, `71705b36`) on every ESP32 env. Phone rings on S3 and the raw LoRa log were
  dropped as candidates (no static gain, operator 2026-11-27). Gate `--changed` green.
- **FORMAL-02 wave 6 (2026-11-27):** web step 3 committed: head parser `src/web_functions/web_request.h`
  (`d528d071`) and `work_webpage` running on it (`d787c11b`, no behaviour change on the 1,247-request corpus, frozen vs
  live rig entry, whitelist empty). Proof groups `web_request` (27 jobs) and `nimble_att_write` (3 active); 13 jobs
  over 15 GB parked with a split plan (BACKLOG FORMAL-WREQ-SPLIT, FORMAL-ATTW-SPLIT). Bitwuzla instead of `--z3`.
- **Campaign FORMAL-02 (resume point `docs/campaign-formal-02-20261127.md`, section "Now"):** committed waves 1 to 4a
  (`3139a4d6` .. `acc07d31`): verifiable ACK and phone-frame parsers, settings migration, one UDP receive handler for
  ESP32 and nRF52 (operator decisions D1/D2/D3/D5), BLE queue fixes from the TLA+ model, NimBLE boundary fixes F1/F2/F6/
  F10, bounded proofs for all new cores. Since then committed: mesh relay model with loud-but-deaf nodes (`4f6ab492`;
  candidate relay rule awaits an operator decision), web wave A steps 0-2 (`28eb83bf`, `1a6c3c63`: shared hex and URL
  decoders, spectrum leak and uninitialised scan buffer fixed, request rig as baseline snapshot), NimBLE GATT write
  proofs (`d8aa2576`). Pushed, tree clean. Next: wave 6 = web step 3 (head parser `web_request.h`, live entry of the
  request rig) in parallel with the `nimble_att_write` proofs; then web waves B and C, heap work for F3, bench test.
- **Bench 2026-11-27:** DK5EN-14 runs the INSTRUMENT image of `acc07d31` (USB flash; the earlier OTA attempt failed
  because the node was in WiFi AP mode). Web request corpus captured (`tools/bench/runs/harness/webcap-dk5en14-20261127.jsonl`).
  T-Deck lag measured: the web server blocks the main loop 2.8-8 s on a weak WiFi link (BACKLOG TDECK-LAG-01).
- **Upstream issues filed 2026-11-27:** #1342 (APRS position exponent), #1343 (mobile app text length byte wraps).
- **Deferred by the operator:** power loss during an update, safeboot web proofs; NimBLE F3 done in FORMAL-02 wave 9.

## Now (2026-11-26)

- **Upstream issues for the library patch wave, 2026-11-26:** filed #1330 (NimBLE), #1331 (arduino-esp32), #1332
  (IDF mDNS/DHCP server/MTU), #1333 (DNS in the tcpip thread), #1334 (Auto Update TLS dates, TLS 1.2), #1335
  (W5100S), #1336 (Safeboot ESP32Async web lib), #1337 (UDP drain and EXTUDP queue), #1338 (APRS encoder, asset
  URL), #1339 (net console handshake), English, assigned DK5EN, neutral wording (texts: `docs/upstream-issue-drafts-20261126.md`). Net console (F2-10 plus FORMAL-NETCON-MARK) filed as #1339, worded as hardening work (operator). #1318 closed (web part in #1328, the A/W
  labels are an app topic); #1309 commented: only SB-06 left, planned with #1336. Open upstream issues of ours now:
  #1309, #1311, #1327 plus #1330-#1341.
- **Operator decisions 2026-11-26 (execbrief):** Safeboot rest goes into #1309 as a comment (gzip upload page, web
  upload drops a staged image; posted). CET-RESTAMP-01: every node with NTP or GPS with fix restamps, GPS counts, on
  by default; filed as #1340; decisions recorded in the concept. BMC jobs over 7 GB are split into slices
  (BACKLOG FORMAL-SPLIT). The release plan line "Safeboot shows MeshCom 4.4" was wrong (the Safeboot page is labelled
  the same in fork and upstream), corrected.
- **Campaign FORMAL-02 started 2026-11-27 (resume point `docs/campaign-formal-02-20261127.md`):** parsers verifiable
  (FORMAL01-SEAMS), settings round trip and migration, then BLE task model, NimBLE and the production web server, then
  a mesh model; all refactors go upstream. Wave 1 committed: `handleACK` core (`src/ack_rx_core.h`), shared id lookups
  (`src/id_table_find.h`), `readPhoneCommand(buf, len)` with `src/phone_frame.h` (drops frames whose header claims more
  than received; checked against the app source), settings migration over 25 release fixtures, nan/inf settings values
  rejected. App bug filed as #1343. Wave 2: bounded proofs for the ACK core and the phone frame decoder (`ce013112`).
  Wave 1b: the UDP receive handlers are one file `src/udp_frame.cpp` with operator decisions D1/D2/D3/D5 (nRF gateways
  show server text, server positions enter the dedup ring at once, every GATE frame stamps liveness, short datagrams
  are OTHER). Wave 3: TLA+ model `specs/tla/bletask.tla` found and the wave fixed BLE-QDROP-01 (silent queue-full
  drop) and BLE-STALE-01 (item of the previous connection applied). Next: UDP parse core proofs, wave 4 (NimBLE
  boundary, production web server; analyses `docs/nimble-boundary-20261127.md`, `docs/web-server-seams-20261127.md`
  in progress), wave 5 mesh model with asymmetric 1-2 W nodes (HB9ZG-49 measurements).
- **FORMAL01-RUN done 2026-11-27, committed `96cd34be` on `fork-dev`:** TLC `--all` 56/56 as expected, BMC `--all --heavy`
  74/74 with 0 unexpected results or tool errors (`specs/tla/RESULTS.md`, `specs/cbmc/RESULTS.md`; local, one runner
  at a time, 15 GB budget, peak 11.3 GB). Every job that ran over 15 GB or into its time limit passes after a
  verifiability refactor or a proof split (operator rule; BACKLOG FORMAL-SPLIT): B-APRS-PATH-01 (`decodeAPRS` path and
  payload as ranges, `src/aprs_path_scan.h`, FCS sum proven on its own), B-APRS-POS-01 (`decodeAPRSPOS` one tag pass,
  bounded reads), B-RM-RANGE-01 (`remote_cmd.cpp` bounded scans and explicit lengths, one strike call site in
  `rmCheck`, division-free `outU32`, `rmCanonical` proven on its own behind `RM_CANONICAL_EXTERNAL`), B-AL-RANGE-01
  (`applink_ws.cpp` payload copy). Each identical to a frozen copy of the old code (differential host tests
  `test_aprs_path_scan`, `test_aprs_pos_scan`, `test_rm_range`, `test_applink_ws_range`; old/new drivers with MeshMap,
  corpus and generated data). Found and fixed: APRS-POS-RANGE-01 (lat/lon such as `1e99` reached an undefined
  float-to-int cast; regression test red before, green after). Gate PASS (4,292 host cases). Upstream issue for
  APRS-POS-RANGE-01: [#1342](https://github.com/icssw-org/MeshCom-Firmware/issues/1342).
- **FORMAL-NETCON-MARK fixed 2026-11-26 (`96cd34be`, #1339):** mark/free only by the current holder under
  `s_hs_mux`; regression test red before, green after; `netconsole.cfg` with `MarkGuard = TRUE`, old state in
  `netconsole_was_*.cfg`. Bench with several connections open.
- **SLEEP-PULLUP-01 (2026-11-26):** `--deepsleep` with `--button off` on a board without external pull-up wakes at once
  (wake pin armed, pull-up only with `--button on`). Operator: fix with `INPUT_PULLUP` before arming; BACKLOG row and
  upstream issue #1341.
- **Upstream sync 2026-11-26:** #1328 (combined) and #1329 (GW-SRV-1324) merged upstream on 2026-11-26 without review
  changes; merged `upstream/dev` `5bca4703` into fork-dev (merge path). All 21 conflicted paths keep fork-dev; the
  auto-merge duplicated `extudp_refresh_decide()` in `src/extudp_refresh.h`, fork-dev side kept there too. Merge tree
  equals the pre-merge tree. Follow-up commit takes HOLD-NONET-01 (`UDP_HOLD_BYTES 0` on T114/T-Echo, until now only
  in the PR branch) and regenerates the macro baseline (also the stale `FLASH_VERSION` 20261122 -> 20261125 from the
  11.25 release). Worktrees `../MeshCom-PR-next`, `../MeshCom-PR-1324`, branches `pr/combined`,
  `pr/gw-server-alive-1324` (local and origin) and the old PR body files in `../` removed. Tag clash
  `v4.40a.11.22` (see the #1316 entry): operator decision 2026-11-26, keep both tags as they are; the fetch
  rejection of upstream's tag is expected, never force-fetch, move or delete either.
- **GW-SRV-1324 on `fork-dev` 2026-11-25:** upstream issue #1324 (IS0GQX-12): with the ISP down but WiFi up a gateway kept setting the "already on the server" bit on RF relays, so neighbouring gateways skipped the upload and nodes heard only by it vanished from the map. Fix: `gwLinkServerAlive()` in `gw_link_status` (a real server frame within 65 s) replaces `bGATEWAY && node_hasIPaddress` at the relay flag and at the phone "server reached" ACK. 28 cases in `test_gw_link_status`, two pin the call sites. Gate stage 1,2 PASS; Opus advisor APPROVED; bench DK5EN-14 S1 -> S0 with a silent server, S1 again once it answers (`tools/bench/runs/harness/gw1324-20261125.summary`). `--srvip` is INSTRUMENT-only. Filed upstream as [#1329](https://github.com/icssw-org/MeshCom-Firmware/pull/1329) (2026-11-26): branch `pr/gw-server-alive-1324` in worktree `../MeshCom-PR-1324`, one commit `7ce34c19` on `upstream/dev` `2dcac7d8`, src only, 33/34 board envs build (`esp32-external-radio` needs its overlay).
- **Combined upstream PR filed as [#1328](https://github.com/icssw-org/MeshCom-Firmware/pull/1328) (2026-11-25):** branch `pr/combined` in worktree `../MeshCom-PR-next`, 13 commits on
  `upstream/dev` `2dcac7d8`, 59 files, +5472/-529. Contents: Auto Update (OTA-LOWHEAP-01, AU-29, AU-30, schedule, TLS
  cap), RAM-WSP-01, RX path with QA-RX-07/02, INA226, gateway hold (always on, 0 B on T114/T-Echo), EXTUDP register
  query with EXT-PEER-01, RM pins/gpio, TD-35, TD-36, `--webhost` (#1323), `hmac_connect.py`. Closes #1303, #1305-#1308,
  #1323, #1325, #1326; refs #1309. Issues filed 2026-11-25: #1325, #1326, #1327; #1306/#1307 texts updated.
  - Gate: all 33 envs build; independent review found two porting defects (`--imax` re-apply in the wrong handler,
    blocking DNS retry per loop on ESP32 without the async resolver), both fixed in the branch; fork host suites over
    the branch fail only for out-of-scope parts. Bench with the branch: DK5EN-1 and DK5EN-92 staged the official
    11.22 from icssw-org (`tools/bench/runs/harness/pr-combined-bench-20261125/trigger.summary`); Safeboot then installed
    it at the next OTA call (the branch has no `--update unstage`); both restored to 11.25.
  - Push and file: `git -C ../MeshCom-PR-next push -u origin pr/combined`, then
    `gh pr create -R icssw-org/MeshCom-Firmware --base dev --head DK5EN:pr/combined --title "Auto Update ohne Speicherfehler, Gateway-Halten, Registerabfrage, kleine Fixes" --body-file docs/pr-combined-body-20261125.md`.
  - Fork follow-up: UDP_HOLD_BYTES 0 on T114/T-Echo exists only in the PR branch (BACKLOG HOLD-NONET-01).
- **WEBHOST-1323 on `fork-dev` 2026-11-25 (`430b6254`, `f4d49105`):** upstream issue #1323, a public DynDNS name was
  refused by the web guard (403). New `--webhost <name>|none`, setup field "Public web host", setting `node_webhost`:
  one name, exact case-insensitive match, any port, no wildcards; empty keeps the old guard. Gate stage 1,2 PASS
  (4,241 Unity cases); Opus advisor APPROVED; bench DK5EN-14 PASS
  (`tools/bench/runs/harness/webhost-1323-20261125.summary`), name cleared afterwards. Next: `/submit-pr`.
  Found on the way: in a fresh clone `test_arduino_esp32_patch` fails (`text=auto` turns the CRLF in
  `tools/tests/fixtures/au_http/*.hdr` into LF) and the two heap-timeline test logs are gitignored, so missing.
- **Released `v4.40a.11.25` (2026-11-25 20:16, Latest, 69 assets) on `fork-dev` `9586d82d`:** Auto Update without the
  low-memory refusal (OTA-LOWHEAP-01, fork issue #3 closed by the release commit), AU-29, AU-30, nRF52 sync word
  `0x24B4` (#1320), wave-3 fixes (#1316), upstream #1321 (synced `cd262938`), TD-35, TD-36. Gate stage 1,2 PASS (4,237
  Unity cases, 1,842 pytest); T-Beam idle heap 64,440 B (+424 B); all 28 `.autoupdate` re-inflate byte-exact; web
  flasher on 11.25 only (31 boards, 0 mismatches), Pages synced. Bench DK5EN-1, -14, -90, -92 on local builds of the
  release. DK5EN-98: the operator runs its Auto Update.
  - Two false starts, both without a published release: the first CI run failed because `release-notes.md` exceeded
    GitHub's 125,000-character release body (fork releases 10.11 to 10.30 moved to
    `docs/archive/release-notes-fork-202610.md`); the second was cancelled for the #1321 sync. The tag was moved twice
    with the operator's consent. Follow-up: a size check for `release-notes.md` in the gate (RELNOTES-SIZE-01).
  - `test_ext_reg` key audit caught the new BLE key `MWAKE` from #1321 (reviewed public, `23347203`).
- **T-Deck fixes 2026-11-25 (from a T-Deck user report on 11.22):** TD-35, the heap trim no longer deletes tabs (the
  public tab vanished at runtime); TD-36, no grey light-theme shadow on the toggle and segment buttons. Committed on
  `fork-dev` (stage 1,2: 4,237 Unity cases green, suite inventory regenerated, change gate PASS); TD-36 bench screenshot PASS on DK5EN-14; TD-37 (re-tune the 40 KB heap floor) open in BACKLOG "Implement".
- **Campaign RC-BENCH closed 2026-11-25 07:30:** [campaign-rc-bench-20261125.md](campaign-rc-bench-20261125.md),
  section "Close". Release candidate `v4.40a.11.25` ready, not tagged. Night 2026-11-24/25: Auto Update check and
  download 3x on DK5EN-1 (V3), -92 (T-Beam), -14 (T-Deck Plus), 9/9 staged, no reboot, no refusal; T-Beam deferred the
  image check to the verify boot twice (AU-30 path). DK5EN-98 on the RC image 15.8 h without reboot. Host gate PASS
  (4,235 Unity cases in 129 envs, pytest 1,842) after a test-isolation fix in `tools/tests/test_hmac_connect.py`.
  - **Waiting for the operator:** go for tag `v4.40a.11.25`; go for the combined PR plus its scope questions (#1306
    QA-RX-07/02, #1307 `--udphold` wording, #1308 EXT-PEER-01, #1309 "Refs" only); PR-branch build of every env and a
    short bench run (no FORMAL-01 in the branch); go for the three issue drafts.
  - Documents: `release-notes.md`, `docs/release-journal.md`, PR text
    [pr-combined-text-20261125.md](pr-combined-text-20261125.md), scope
    [pr-combined-scope-20261125.md](pr-combined-scope-20261125.md), issues
    [upstream-issue-drafts-20261125.md](upstream-issue-drafts-20261125.md).
  - Operator decisions 2026-11-24: no mbedTLS copy, one combined upstream PR (TLS allocation cap travels with AU),
    desk commit `35ae3418` (WX table) ships host-tested, sensitivity margin not testable on the table.
- **Upstream sync 2026-11-24:** merged `upstream/dev` `68286e07` (#1320): nRF52 sync word `0x242B` -> `0x24B4` from one
  source (`src/lora_syncword.h`, `154014dc`) and two `tools/hmac_connect.py` commits. No conflicts; macro baseline
  regenerated; host gate stage 1,2 PASS (five board builds, not every env). Code review (Opus, high): sound as code.
  The mixed old/new nRF52 bench test and the build of every env are done (campaign RC-BENCH). `HMAC-WIN-01` (Windows hang in `hmac_connect.py`) is upstream's to fix.
- **Next upstream PR (plan Fassung 12):** one combined PR, wave 4: Auto Update (OTA-LOWHEAP-01, AU-29, AU-30,
  AU-23, TLS allocation cap), small fixes (#1305, #1306, INA226), gateway (#1307, #1308), remote management (#1303),
  `hmac_connect.py`. Still open: the NIGHTLY-01 condition (operator).
- **TESTGATE-01 closed 2026-11-24:** see "Running campaigns". The FORMAL-01 patches and the formal rework noted below
  as uncommitted are committed (`9696a3ba`, `6bbca7a2`, `8cc67569`); the "likely GitHub-side" download failure below
  was AU-28, the fork's own HTTP client patch, fixed.

## Earlier (2026-11-23)

- **Formal checks reworked, unrun (2026-11-23):** review [formal-review-20261123.md](formal-review-20261123.md), how to
  run [`specs/README.md`](../specs/README.md). Runners repaired, tautologies removed, `netconsole.tla` rewritten, heap
  models archived, tiers and budgets for the bounded jobs, self-test and drift check in stage 2 of the host gate. Runs stay
  local on the Mac (operator: no GitHub run). Models were edited without a parser and nothing ran: BACKLOG
  `FORMAL01-RUN` is the next step and starts with `specs/tla/run_tlc.sh --sany-all`. Predicted, unconfirmed defect in
  the net console slot takeover: BACKLOG `FORMAL-NETCON-MARK`. Not committed.

- **FORMAL-01 (library patches and formal-check fixes), code phase:** campaign
  [campaign-formal-01-20261123.md](campaign-formal-01-20261123.md), status per review finding
  [review/formal01-20261123/README.md](review/formal01-20261123/README.md). Operator 2026-11-23: finish the fixes now
  (code, review, fix, commit); tests and bench later (BACKLOG `FORMAL01-BENCH`, `FORMAL01-GAPS`); TLA+/BMC another day
  and only on explicit request (`FORMAL01-RUN`, `tools/regression.sh --formal`). Open next: `FORMAL01-1B`,
  `FORMAL01-SEAMS`, `FORMAL01-UP`.
  - In the tree, uncommitted: 3a/3b library patches (NimBLE NB-01..07, W5100S ETH-07, safeboot ESP32Async bump, lwIP
    MTU guard, arduino-esp32 AE-01..03, TLS date check + TLS 1.2), 3c (patched mDNS and DHCP server objects, NimBLE
    max length 300 + prep entries 2, TLS allocation cap, DNS via tcpip thread), 3d (UDP drain F2-5, queueExtern
    F2-14, net console slot F2-10, APRS F3-8, NUL in asset URL), the `--update dlverify` switch.
  - Next: advisor verdict on 3b+3c, then the gate (board builds sequential, link proof for the overrides, host stage
    1,2 without `--formal`), then commit on fork-dev.

- **AU-28 / AU-29 / AU-30 fixed (2026-11-24):** download `conn -7` (AE-01v2), T-Beam TASK_WDT in the staging erase,
  and the T-Beam heap at the web Install: early stack restart, dry run deferred to a verify boot before WiFi when memory
  is short, one BLE pause per click. Bench: T-Beam 10/10 web installs, Install now -> verify boot -> Safeboot -> 11.22
  PASS; V3 unchanged. DK5EN-92 now runs CI 11.22, DK5EN-1 the AU-30 bench build with 11.22 staged. Campaign doc
  section "2026-11-24".

- **OTA-LOWHEAP-01 running (fork issue DK5EN/MeshCom-Firmware#3):** ESP32-S3 Auto Update refuses with "Not enough
  free memory" after long uptime (field, 11.22 rollout). Campaign
  [campaign-ota-lowheap-01-20261122.md](campaign-ota-lowheap-01-20261122.md); analysis
  [rca-ota-lowheap-01-20261122.md](rca-ota-lowheap-01-20261122.md); RAM hunt
  [ota-lowheap-ram-hunt-20261122.md](ota-lowheap-ram-hunt-20261122.md). Subsumes AU-24 and AU-25.
  - Done 2026-11-22: CI static RAM gate on the ESP32 linker regions (`06b3a6db`); 21 KB growth on the V3 attributed
    (71 % upstream); operator decisions D1-D10 (measure first, no TLS reserve, CI fails above +1 KB, mailbox on
    demand, hold 1 KB, rings 2 KB, NBR unchanged). Code fixes wait for the red.
  - Overnight run 2026-11-22 14:30 to 2026-11-23 07:30: INSTRUMENT `1184177d` on DK5EN-1 (gateway, 2 dBm, operator
    exception), -92, -14, -90 and DK5EN-98 (OTA-flashed 15:02, BLE McApp, reference only), displays off on the OLED
    nodes, `--heaplog 60`. Detached processes on the Mac (PPID 1, not screen): meshloggers, `serial_capture.py`
    (RAK), `reboot_watch.py`, `caffeinate`. Logs: `tools/bench/runs/harness/ota-lowheap-night-20261122/`.
  - Evening 2026-11-22: web GUI of all 5 nodes open in Chrome, an in-page cycler loads one page per minute (web load
    like the field). Heap flat, no leak; the first AU check after boot splits the largest block once (86 -> 61 KB on
    the V3), repeated checks do not (ratchet test). Advisor: the split is not the field cause; next tests are the
    splitter owner (`--heapwatch`/`--heapgap` INSTRUMENT build, image saved as `heapwatch-v3-firmware.bin/.elf` in the
    run folder) and warm reboot vs power cycle with phone + update page on 11.21. Plan in the campaign doc.
  - 2026-11-23 06:00: `tools/bench/ota_lowheap_trigger.py` runs check + install (stage only, never apply) three
    times on DK5EN-1, -92, -14. Next: read `trigger.summary`, the `[INSTR-HEAP]` curves (free, largest block) and
    `reboot-events.log`; red = `lowheap` refusal. Then the fix wave (update after a fresh boot, D7-D10) with
    red-before tests; DK5EN-1 stays gateway and DK5EN-98 stays on the INSTRUMENT image until the new fork release on 2026-11-23, which upgrades the whole fleet (operator).
  - 2026-11-23: fixes A + B committed (`878ebef4`), V3 green on the INSTRUMENT image. A/B test: chain verification
    off on the download host saves nothing measurable (67.0 vs 66.6 KB), switch removed.
  - 2026-11-23 evening: knockout runs R0-R7 done on DK5EN-1 and DK5EN-92 (`52f044b9`,
    `tools/bench/ota_lowheap_knockout.py`): the download needs 66-69 KiB whatever is on; web server off is the only
    switch (+6 KiB). Half the peak are the two 16717 B mbedTLS record buffers. T-Beam with web off passes the gate and
    downloads, then fails `nomem` on the 32 KB inflate dictionary (largest block 22.5 KB). T-Beam PSRAM: built with
    `BOARD_HAS_PSRAM`, reports 0 at runtime (open).
  - 2026-11-23 evening: mbedTLS output buffer 4 KB + (a') arena committed (`469bb942`, advisor ok, gate PASS, link
    proof esp32/esp32s3). Bench: check job runs with the arena on V3 and T-Beam. T-Beam gets the 32 KB buffer in both jobs on the plain image and passes the gate with web on (the earlier "no buffer" came from the heapwatch image; plain images only from now on). **Open:** the download fails on every image incl. pre-FORMAL-01 builds since about 18:10 (`tls 51/52` is the socket fd, a logging bug; Mac download works; likely GitHub-side, not proven), so the image check after the download is unmeasured. With the reserved buffer the 4 KB send buffer saves no job peak (accepted). T-Beam PSRAM: unflagged on
    purpose (R3-02/MEM-04), closed. Resume: campaign doc, last section. Desktop:
    `ota-lowheap-checkliste-20261123.html`, `-heapmap-`.
- **PR #1316 merged upstream (2026-11-22), synced:** [campaign-pr-wave3-20261122.md](campaign-pr-wave3-20261122.md).
  21 issues closed (#1287-#1302, #1304, #1310, #1312, #1314, #1315). Merge `dc5ea81c` keeps fork-dev on every path
  (upstream copies differ only in comments); tree unchanged, gate stage 1,2 PASS, V3 and RAK4631 build. Worktree
  `../MeshCom-PR-next` and `pr/wave3` (local and origin) removed. Open: 13 desk links (`1830d8ed`, `45732840`) wait for the desk's
  next fork-dev sync. Tag note: upstream now has its own `v4.40a.11.22` (on `5db0a4f5`), name clash with the fork
  tag of the same name; `v4.40a.11.23` is free on both remotes.
- **Open upstream tracking issues, all implemented on fork-dev (checked 2026-11-22):** #1303 (RM cards, RM1
  `pins`/`gpio`), #1305 (RAM-WSP-01), #1306 (QA-RX-03, BL-02; PR ~12-04), #1307 (`--udphold`), #1308 (EXTUDP register
  query; ~12-11), #1309 (AU schedule, AU-23, SB-06; ~12-18), #1311 (ACK-AGE-01, CSMA-01/03/05, IDEE-04; after the 24 h soak). Bench still owed: SB-06, RM Queues
  card Read button, ACK-AGE-01 beyond DK5EN-98.
- **New finding (2026-11-22, upstream behaviour):** with `--gps on` and no GPS module the ESP32 main loop resets
  `posinfo_interval` to 1800 s after 10 GPS polls, so `--postime` has no effect (`esp32_main.cpp`, `igps`). Not
  filed yet.
- **Wave 3 fixes done (2026-11-22):** [campaign-wave3-fixes-20261122.md](campaign-wave3-fixes-20261122.md), all 11
  issues gated and benched, upstream in #1316; #1314 (T114 dark theme, `--msgwake`) `57acc7c3`
  ([campaign-t114-dark-20261122.md](campaign-t114-dark-20261122.md)), T114 colours still field.
- **Wave 3 by 2026-11-26 (operator 2026-11-21):** 2-4 topical PRs from `upstream/dev` (network/gateway,
  commands/APRS, display/position, update/sensors). Content: fork fixes already done (ETH-06, `temp(aprswx)` as a
  real fix, CMD-DASH-01, AU-27, TD-LOCK-01, TBEAM-SLEEP-01) plus the ticket fixes that pass gate and bench by
  2026-11-24; the rest goes with wave 4 or a second fix PR. Order: SEC-DUMP-01 first, then plan by plan.
- **Upstream issues** (icssw-org, English, assigned to DK5EN; PR bodies use `Closes #N`): not filed are AppLink
  (upstream #1276 exists; never post there). Closed topics: see
  [campaign-pr-wave3-20261122.md](campaign-pr-wave3-20261122.md).
- **Operator open:** accept the desk close proposals P-0053, P-0104, P-0125; reopen P-0167 at the next problem-file
  sync; CET-RESTAMP-01 answers; NIGHTLY-01 parked; remote branch `origin/backup/fork-dev-code-review-xdxqzv-fbb5e966`
  (19 commits not in fork-dev, 2026-10-26) kept until the operator decides.
- **Field open:** ETH-06 confirmation on DB0AIS-12 (operator answers 2026-11-22: EXTUDP to MeshDash is off, so the hang path is idle there; router logged nothing; details in `issue-rak-dhcp-after-reboot-db0ais.md`); AppLink app side with the app maintainer; app side of unsigned
  pong ids.

## Archive

- Day detail 2026-11-15 .. 2026-11-21: [archive/resume-journal-20261115-20261121.md](archive/resume-journal-20261115-20261121.md). Release `v4.40a.11.22` facts: [release-journal.md](release-journal.md).

## Fleet

- **DK5EN-98** (production gateway) and **DK5EN-14** (T-Deck Plus, 192.168.68.77): CI image `v4.40a.11.22` via OTA.
  DK5EN-98: `--setlog on` until the ACK-AGE-01 run under load, then off (OK given 2026-11-15); any other work needs
  an explicit OK.
- **DK5EN-1** (new Heltec V3, .80), **DK5EN-90** (RAK, INSTRUMENT, .78), **DK5EN-92** (T-Beam): local images of the
  11.22 commit; AppLink off, ExtUDP off on -1 and -90.

## Running campaigns

- **LORA-BYTES-01 (research, 2026-11-29/30):** [campaign-lora-bytes-01-20261129.md](campaign-lora-bytes-01-20261129.md),
  results in [research/lora-bytes/](research/lora-bytes/README.md). A binary MC5 frame needs 55.5% of the MC4 airtime, 52.7% with
  text compression. Wave 4a (`06-frame-count.md`): fewer frames beat fewer bytes; HEY relay cap, HEY interval, POS repeat
  suppression and a 30 min time beacon bring MC4+MC5 to about 0.72-0.81 of today's MC4 airtime if MC4 follows too. Wave 4c:
  German MC5 concept for the ICSSW team, [architecture/12-mc5-protokoll.md](architecture/12-mc5-protokoll.md), twelve decisions
  as execbriefs (section 7). Approved 2026-12-02 (section 4.1): MC5 gets its own radio profile (own sync word, SF one step
  below the country profile, frequency and bandwidth of the country stay; on EU8 SF10) and goes on air directly after the
  sender's MC4 frame, inside the post-RX CSMA hold of legacy nodes; transition load about 1.27 instead of 1.555. Concept
  reviewed and reworked 2026-12-02: SF9 dropped (link budget from the HEY relay reports, `tools/lora_corpus/linkbudget.py`:
  SF10 loses 11.6 to 24.1% of today's links, SF9 24.1 to 39.2%); the MC5 copy in the 12 to 18 month transition is field proof,
  not interoperability, cutover by measured deployment rate; no MC5 frame without an MC4 twin, so file transfer starts after
  the cutover. Added 2026-12-02: source routing for personal messages (section 4.9, decision 12): one header bit, path
  discovery by the flooded first message and its receipt, every failure falls back to flooding, active after the cutover.
  Concept phase, no firmware. Open: SF10 on the bench, the post-RX hold as a rule upstream (upstream `dev` holds
  only 0.1 to 1.5 s for aged frames), guard gap and retune time, sync word choice across chips, first byte from 0x80,
  cutover thresholds, operator answers.
- **Test gate rework (TESTGATE-01):** closed 2026-11-24, [campaign-test-gate-20261123.md](campaign-test-gate-20261123.md). Full
  host gate green (162 s warm); `tools/regression.sh --changed` is the gate for wave commits. Step 3.8 (extraction from `src/`) deferred.
- **Ticket triage 2026-11-21:** [campaign-ticket-triage-20261121.md](campaign-ticket-triage-20261121.md) -- the fixes for wave 3.
- **Release train 2026-11-15:** [campaign-release-train-20261115.md](campaign-release-train-20261115.md) -- the active one.
- **Channel access stabilisation** (ACK-AGE-01, ACK-CANCEL-01, CSMA-04/02, CSMA-03, PWR-01/02, soak): dates and exit
  criteria in the campaign doc, section "Parallel tracks".
- **Upstream waves 2-7:** the release plan is the operator's Desktop HTML (Fassung 12, 2026-11-25, with the checklist), not a repo file; the
  repo copy was removed 2026-11-16 (operator: double work, always outdated). Wave list also in the campaign doc.
- **GPSV4-01, GPIO-01, INA226-HELTEC-01:** field feedback only (BACKLOG "Field").

## Rules and recipes

- Branch model, gates, toolchain traps, bench rules: [CLAUDE.md](../CLAUDE.md). Bench fleet, ports, flashing: the
  local `/bench` skill and `tools/bench/fleet.json`.
- Every local fork build: `export MC_AU_DEV_CHANNEL=1` (dev update channel is a build flag since `6c84a46c`).
- Releases: `/release-firmware`; never a same-day `.N` release (the AU tag parser rejects it). Read `OTA-LOWHEAP-01` (Auto
  Update low heap) in the backlog before the next release.

## Where things are

- Open work: [BACKLOG.md](BACKLOG.md) 3.2. Closed rows since 2026-11-16:
  [archive/backlog-closed-20261116.md](archive/backlog-closed-20261116.md), since 2026-11-15
  [archive/backlog-closed-20261115.md](archive/backlog-closed-20261115.md); full row history:
  [archive/backlog-rows-20261107.md](archive/backlog-rows-20261107.md), older
  [archive/backlog-closed-20261024.md](archive/backlog-closed-20261024.md).
- Fork vs upstream feature list: [features-vs-upstream-20261114.md](features-vs-upstream-20261114.md).
- Defect IDs: [architecture/08-defect-catalogue.md](architecture/08-defect-catalogue.md). Tests:
  [test-suite-map.md](test-suite-map.md).
- Releases: [release-journal.md](release-journal.md), [release-notes.md](../release-notes.md). Plan view:
  [campaign-gantt.html](campaign-gantt.html).
- Older session journals: `archive/resume-journal-*.md`.
