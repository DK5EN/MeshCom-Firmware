# Campaign AU-31: auto-update on ESP32-S3 without PSRAM

Branch `feat/au-s3-nopsram` from `fork-dev` `9245542c`. Status: **done; field test on Helmut's Supreme passed 2026-12-07, merge into `fork-dev` next**. Approved by the operator 2026-12-06. Wave-start snapshot: HEAD `9245542c`, `git status`: ` M docs/RESUME.md` (not ours, stays unstaged), `?? docs/campaign-au31-...` (this doc).

## Trigger

T-Beam Supreme (Helmut), `chan;dev`, install of `v4.41a.12.06`: download 1,251,789 B ok, then
`[AU];dry;nomem;dict;1;mem;0` -> `refuse;nomem` -> `fail;nomem`. Log: `~/Desktop/T-Beam Supreme.txt`.

## Root cause

- The dry-run inflate needs the 32 KB dictionary (served by the AU buffer, `dry;dict;buf32`) plus `DryMem`
  (11,412 B, `alloc;end;...;max;11412`). The internal heap had no 11.4 KB block left (check: free 31,736, largest
  10,228; download minimum 4,100).
- AU-30's way out (`fwDryDeferOk`: stage with verify mark, dry run on a verify boot before WiFi/BLE) is gated by
  `AU_BLE_PAUSE && !psramFound()` (`src/esp32/fw_update_net.cpp:1652`). `AU_BLE_PAUSE` is 1 only on
  `CONFIG_IDF_TARGET_ESP32` (`src/esp32/fw_update_net.h:245`), so an S3 without PSRAM refuses.
- The Supreme ran without PSRAM: the AU buffer is only taken when `psramFound()` is false (`buf32Acquire`, line 497),
  and the log shows `buf32;ok;33440`. Whether the unit has no PSRAM or its init fails is unknown; the env has no
  `BOARD_HAS_PSRAM`, so no `[PSRM]` line is printed.
- On the S3 BLE is never paused during the job, so NimBLE keeps its heap through CHECK and DOWNLOAD.
- Heltec V3 (also S3 without PSRAM) passes the same path on the bench (DK5EN-1, 2026-11-24: about 90-103 KB free).

## Operator decisions (2026-12-06)

- A, B and C, one feature branch. C on every S3 without PSRAM, decided at runtime (includes Heltec V3 and the
  production gateway DK5EN-98 at its next update). This reverses the AU-20 "no S3 auto-update pause" decision.
- Handover: local build of `ttgo_tbeam_supreme` to the Desktop; Helmut installs it by OTA, then updates by AU to the
  official dev build and captures the serial log.
- Bench proof of A on DK5EN-1 before the handover.

## Design

- **A**: the deferral is allowed on every ESP32 without PSRAM. New pure helper in `src/fw_update.h`, for example
  `fwDryDeferTarget(bool psram)` (returns `!psram`); the call site passes `psramFound()`. Classic behaviour unchanged.
  The verify-boot route has no classic-only guard (`fwNetVerifyBoot`, `fw_update_net.cpp:2702-2790`; caller
  `esp32_main.cpp:2699`; apply `esp32_main.cpp:3300-3323`).
- **B**: two short boot lines on every ESP32 env (each under 64 B): `[BOOT];psram;found;%u;size;%u` from
  `psramFound()` and `ESP.getPsramSize()`, and `[BOOT];chip;%s;rev;%u;pkg;%u;flash;%u` (`ESP.getChipModel()`,
  revision, `esp_efuse_get_pkg_ver()`, `ESP.getFlashChipSize()`). Helmut's unit is a T-Beam Supreme V3.0 (2022-11-02)
  whose S3 Core is specified with 8 MB PSRAM; `found;0` on it means the chip is missing or its init fails. The S3 SDK
  here (IDF 4.4) has no `PSRAM_CAP` eFuse field, so the firmware cannot tell those two apart; an `esptool chip_id` or
  the chip marking can (follow-up).
- **C**: the plain job-level pause (`esp32BlePause` / `esp32BleResume`, compiled on every target, pause only when no
  phone is linked) runs on the S3 when `!psramFound()`. Classic unchanged. **Stays classic-only**: the forced pause and
  the BLE guard (`esp32BleForcePause`, `auBleGuardStart`, which disconnect a linked phone; the forced S3 deinit
  panicked before, its 100-cycle clean run was INSTRUMENT-only and predates NB-06), the early restart, the
  `buf32Detach` restart chain, `FWNET_TASK_STACK`, `PHONE_RINGS_DYNAMIC`. So the compile-time gate splits: the job
  pause gets its own runtime decision (pure helper, for example `fwAuJobBlePause(bool classic, bool psram)`), the
  rest keeps `AU_BLE_PAUSE`.
- **Bench injection** (INSTRUMENT only): `--update drynomem` arms a one-shot that makes the stageFinish dry run return
  `nomem` once. The verify-boot dry run is never forced. A release image must not contain it.
- **Heap map** (operator 2026-12-06, light variant, release build, no RAM cost): new module
  `src/esp32/au_heapmap.{h,cpp}`, `auHeapMap(const char *step)`, called by the AU job at check start, after the TLS
  handshake, after the download and before the dry run (CHECK and INSTALL). Per step one line per memory class
  (internal 8-bit, DMA, 32-bit-only/IRAM, PSRAM) from `heap_caps_get_info`: free, allocated, largest block, minimum,
  used and free block counts; plus the AU buffer held and the task count. Output through `auLog` (Serial, so it
  reaches the Supreme's USB-CDC; plain `printf`/`heap_caps_print_heap_info` go to UART0). W2 adds BLE's share: free
  and largest block before and after the job pause. The existing boot marks (`[HEAP] ... (wifi|udp|web|mdns|...)`)
  cover WiFi and the network services. The per-owner INSTRUMENT tool (`--heapowners`) stays out: it costs 10-23 KB.
- NimBLE patches (AU-19, AU-20, NB-01..07) run on every ESP32 env, release builds included (`tools/nimble_patch.py`
  as `pre:` in `[env]`).

## Plan critic (Opus, 2026-12-06) and what changed

- `auLog` is file-local (anonymous namespace, `fw_update_net.cpp:202-2153`): W1 exports it through `fw_update_net.h`.
- Heap-map lines stay under 64 B: `auLog` ends in `Serial.printf("%s")` and `Print::printf` allocates at 64 B and
  above, at the moment the heap is lowest. One short line per memory class and step.
- Step names: `chk0` (check start), `get200` (session open, headers read; the TLS handshake runs inside `http.GET()`,
  `fw_update_net.cpp:861`), `dlend` (download done), `dry0` (before the dry run). Duration of one map logged once.
- Memory classes with exact caps: `MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT`, `MALLOC_CAP_DMA`, `MALLOC_CAP_INTERNAL`,
  `MALLOC_CAP_SPIRAM` (printed only when PSRAM is found).
- C's S3 side effects named in W2 (`fw_update_net.cpp:1875-1905, 1972, 1990-2000`): with a phone linked, `phoneHeld`
  makes `fwShedAllowed()` false (`fw_update.h:1161`), so KISS and net-console shedding stop; the error token becomes
  `lowheap_ble_off` (counts) or `lowheap_phone` (does not). Each follows the runtime pause decision, host-tested.
  `mcau.js:44` reads `data-blepause` (`web_functions.cpp:3796`): in scope for W2.
- The fake build tag is dropped: an untagged local `4.41a` sees every dated `v4.41a.MM.DD` as newer
  (`fw_update.h:186-189`).
- Red-before for a new helper: the test runs first against a stub that copies the old rule (`classic && !psram`).
- All `pio` board builds run by the orchestrator, one at a time; implementers run only their native env.
- W3 adds a 100-cycle S3 pause run and a run of the release image; W4 builds every ESP32 env plus both safeboots
  (`fw_update.h` is compiled into safeboot).
- Airgap is RAM-only (`docs/bench-airgap.md:12`): the verify-boot restart, the safeboot handover and the official
  `v4.41a.12.06` run without it. The stored TX power of DK5EN-1 is checked to be at most 2 dBm before W3 step 4.
- DK5EN-98 risk: after C the production gateway runs a NimBLE deinit/reinit at every CHECK; a failed resume leaves BLE
  off until reboot (5 retries, `esp32_main.cpp:4973`), a panic reboots the gateway. The W3 100-cycle run is the
  acceptance bar before C reaches DK5EN-98.
- Helmut's fix lasts one update: after the handover he runs the official `v4.41a.12.06` without A/B/C. The handover
  note says so. Path: Helmut's log -> merge into `fork-dev` -> operator merges into `fork-nightly`.

## Waves

| Wave | Content                                                                  | Who                                     | Est.            |
| ---- | ------------------------------------------------------------------------ | --------------------------------------- | --------------- |
| W1   | A + B + heap map + bench injection, host tests                           | implementer Sonnet medium; advisor Opus | 45 min, ~$5     |
| W2   | C + BLE share in the heap map, host tests                                | implementer Sonnet medium; advisor Opus | 50 min, ~$6     |
| W3   | Bench on DK5EN-1 (Heltec V3, S3 without PSRAM): INSTRUMENT, then release | orchestrator; evaluator Sonnet high     | 90-120 min, ~$2 |
| W4   | All ESP32 envs + safeboots, full host gate, Supreme image, docs, note    | orchestrator                            | 60 min          |

W1 and W2 share `fw_update.h`, `fw_update_net.cpp`, `esp32_main.cpp` and the test file: serialized, commit per wave.

### File ownership

| Wave | Exclusive files                                                                                                                                                                                                                                                                                               |
| ---- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| W1   | `src/fw_update.h`, `test/test_fw_update/test_main.cpp`, `src/esp32/fw_update_net.cpp`, `src/esp32/fw_update_net.h`, `src/command_functions.cpp` (`--update` dispatch only), `src/esp32/esp32_main.cpp` (boot line), new `src/esp32/au_heapmap.{h,cpp}`                                                        |
| W2   | `src/fw_update.h`, `test/test_fw_update/test_main.cpp`, `src/esp32/fw_update_net.cpp`, `src/esp32/fw_update_net.h`, `src/esp32/esp32_main.cpp`, `src/esp32/au_heapmap.{h,cpp}`, `src/web_functions/web_functions.cpp` (status value at :3796 only), the `mcau.js` that reads `data-blepause` (hint text only) |
| W3   | none in `src/`; logs and summaries under `tools/bench/runs/harness/au31-20261206/`                                                                                                                                                                                                                            |
| W4   | this doc, `docs/RESUME.md` (only after the operator's pending edit is committed or set aside, see snapshot), `docs/BACKLOG.md`, `docs/architecture/08-defect-catalogue.md`, `docs/test-suite-inventory.md` (generated), handover note on the Desktop                                                          |

### Acceptance per wave

- **W1**: host test for the deferral helper, red against a stub of the old rule, green after; the call site at
  `fw_update_net.cpp:1652` uses it. `--changed` gate green. Built `heltec_wifi_lora_32_V3` and `ttgo_tbeam_supreme`
  release images contain the boot-line and heap-map format strings and not `drynomem`; the INSTRUMENT image contains
  all three.
- **W2**: host tests for the pause helper (S3 no PSRAM -> pause, S3 PSRAM -> none, classic -> unchanged) and for the
  shed / lowheap token decisions, red before, green after. The pause logs BLE's share (free and largest block before
  and after). Classic T-Beam: no AU behaviour change (advisor). `--changed` gate green; T-Deck (S3 with PSRAM) builds.
- **W3** (real surface, DK5EN-1, USB capture, identity guard first, `--airgap on`, 2 dBm):
  1. INSTRUMENT image: boot line `psram;found;0`; a CHECK prints the heap map at `chk0` and `get200`.
  2. `--update bleguardcycle 100` with no phone linked: no panic, heap after vs before.
  3. 20 x `--update checknow` (spaced past the check cooldown; the plain pause runs only on a real CHECK, the 100
     cycles of step 2 are the forced pause): each CHECK pauses and resumes BLE (`[AU];ble;...` lines), no panic; after the last
     one a BLE scan from the Mac sees DK5EN-1 advertising.
  4. Stored TX power <= 2 dBm checked. `--update drynomem`, then install from the dev channel: `dry;defer;nomem`,
     staged, verify boot ok, safeboot handover, node boots `v4.41a.12.06`.
  5. Release image of the branch (same flags as the handover, `MC_AU_DEV_CHANNEL=1`) flashed: boot line, one CHECK
     with pause/resume and heap map, BLE scan sees the node. It stays on DK5EN-1.
- **W4**: every ESP32 app env plus `esp32-safeboot` and `esp32-S3-safeboot` build (sequential);
  `tools/regression.sh --stage 1,2` green; Supreme release image with `MC_AU_DEV_CHANNEL=1`, untagged, artifact string
  scan; German handover note on the Desktop (install by OTA, disconnect the phone app before the update, capture serial
  from boot through the update, what the log should show, the next nightly needs the merged fix).

## Permission prompts to pre-allow

- `git commit` on `feat/au-s3-nopsram` (W1, W2, W4).
- `pio run` board builds (orchestrator, sequential); `pio test -e native_fw_update` (implementers).
- USB flash of DK5EN-1 (W3, three flashes); serial capture on DK5EN-1's USB port; a BLE scan from the Mac.
- No push, no tag, no release, no OTA flash, DK5EN-98 untouched.

## Wave log

- **W1** (2026-12-06): `fwDryDeferOk(classicTarget, psram, nomem, sha)` defers on any ESP32 without PSRAM; boot lines
  `[BOOT];psram;found;..;size;..` and `[BOOT];chip;..`; heap map `src/esp32/au_heapmap.{h,cpp}` at `chk0`/`inst0`,
  `api200` (release JSON), `get200` (asset), `dlend`, `dry0`; `auLog` exported; `--update drynomem` (INSTRUMENT).
  Regression test `test_dry_defer_on_any_esp32_without_psram_for_nomem_with_a_verified_digest`: red against the old
  rule and against a mutation that ignores PSRAM, green with the fix. Advisor (Opus): APPROVED, two nits applied.
  `--changed` gate PASS (30 Unity envs, 1058 cases, 5 board links). V3 and Supreme release images: boot and heap-map
  strings present, `drynomem` absent; INSTRUMENT V3 contains it. RAM 40.4 % (V3), 40.5 % (Supreme).

- **W2** (2026-12-06): `fwJobPlainBlePause(classic, psram)` (`classic || !psram`); the `#else` branch of the job
  body's `#if AU_BLE_PAUSE` block pauses the plain NimBLE stack on an S3 without PSRAM (`esp32BlePause`, declines while
  a phone is linked); shed, error tokens and the resume loop follow from `blePaused` / `phoneHeld` unchanged. BLE share
  `[AU];hm;ble;f;<f0>;<f1>;b;<b0>;<b1>`. Web: `data-blepause` = plain pause on this board (hint), new `data-bleguard`
  = forced pause exists; state G without the guard says "disconnect it, then check again" + Check now instead of
  "Pause Bluetooth and check" (`mcau.js`, `web_assets.h` regenerated). The implementer's proposal to zero `in.phone`
  on the S3 (`au_web.cpp`) was rejected: it would show "phone has disconnected" while it is linked. Its silent early
  return in the `ble` click handler was reverted (the handler already fails with a logged refusal).
  Tests: helper truth table red against the old rule and a `!psram`-only mutation; source pin bounded to the `#else`
  branch, red on the W1 tree and on a mutation; webgui check "G without BLE guard" red against the old blob.
  Deviation: no new shed / token test, the code there is unchanged, so nothing can be red before (advisor
  should-fix, recorded). Advisor (Opus): APPROVED; two nits applied (pin bound, TD-30 comment). Supreme and T-Deck
  Plus build. Generated: `test/test_web_diff/live/web_request_live.cpp`, `docs/test-suite-inventory.md`.

- **W3** (2026-12-06/07, DK5EN-1, summary `tools/bench/runs/harness/au31-20261206/w3.summary`):
  - INSTRUMENT image: `[BOOT];psram;found;0;size;0`, `[BOOT];chip;ESP32-S3;rev;0;pkg;0;flash;8388608`. 100 forced BLE
    cycles, 100/100 resumed, heap 96,560 -> 96,652 B, no panic.
  - 20 real CHECKs with the plain pause: 20 started, 20 paused, 20 resumed, no reboot or panic. BLE holds 44,876 to
    44,976 B of internal heap. One heap map takes 600 us. BLE from the Mac afterwards: connect, notifications, advert
    again after 357 ms.
  - Dev channel, `--update drynomem`, install, apply: download 1,239,268 B in 9.9 s, `[AU];dry;defer;nomem`,
    `apply;verify_boot`, `verify_boot;ok` (213,408 B free on the verify boot), safeboot applied 1,838,832 B in 11 s,
    the node came up on `v4.41a.12.06` and reached the gateway server.
  - Release image of the branch: boot lines, heap map at `chk0` and `api200`, pause +44.9 KB, resume ok, BLE advert
    after 109 ms. It stays on DK5EN-1.
  - Learned on the way (no code change): the prod channel lists the undated official `v4.41a` (`newer;0` for an
    untagged 4.41a); on the S3 `--update install` first runs a check and the second install starts the download (the
    chained download needs the classic BLE guard); `--update checknow` exists only in INSTRUMENT images; an untagged
    image that installed a tag by AU does not offer it again (`fwShouldInstall` reinstall guard, `fw_update.h:428`).
    DK5EN-1 now stays on the dev channel (`--updchan dev` is saved).
  - Deviation: the planned Sonnet evaluator was not used; the verdicts above were counted from the raw logs by the
    orchestrator (`/tmp/au31/w3_summary.py` logic, reproduced in the summary file).

- **W4** (2026-12-07): 32 of 33 ESP32 envs build, both safeboots included (release flags, `MC_AU_DEV_CHANNEL=1`; the
  tracked `safeboot*.bin` restored afterwards). `esp32-external-radio` stops at its `#error` that needs
  `EXTERNAL_RADIO_HOST`/`_PORT` from a build overlay; the file is untouched here (last change `67c13ac2`). Full host
  gate `tools/regression.sh --stage 1,2`: PASS, 172 Unity envs, 5006 cases. Handover on the Desktop:
  `MeshCom-AU31-ttgo_tbeam_supreme-firmware.bin` (SHA-256 `bb33592d9fe7fdb0...`, from `12f50013`, untagged, dev
  channel compiled in, no INSTRUMENT), the `.elf` for crash decoding, and the German note
  `AU-31 T-Beam Supreme - Anleitung fuer Helmut.md`. BACKLOG row AU-31 (Field).
  - Deviations: `docs/RESUME.md` not updated (the operator's uncommitted edit from before this session is still
    open); no entry in `08-defect-catalogue.md` (AU items are tracked in campaign docs and BACKLOG, as AU-30 was).

## Field result (2026-12-07, Helmut's T-Beam Supreme)

Serial log from the OTA install of the branch image through the AU to the official dev build (raw log kept off the
repo: it carries a callsign, a position and a WiFi name).

- `[BOOT];psram;found;0;size;0`, `[BOOT];chip;ESP32-S3;rev;0;pkg;0;flash;8388608`: PSRAM is not seen at runtime;
  package 0 has no in-package PSRAM, so an 8 MB PSRAM on this board would be an external chip that is either missing or
  does not start.
- CHECK: plain BLE pause freed 35,012 B (77,080 -> 112,092 B internal free), `check;tag;v4.41a.12.06;newer;1`, resume
  ok.
- DOWNLOAD: pause freed 45,272 B (74,180 -> 119,452 B), 1,251,789 B in 11.2 s, at `dry0` 83,264 B free with a largest
  block of 29,684 B, so the 11.4 KB dry-run state fit: `dry;dict;buf32`, `stage;ok`, no deferral. Fix C did the work;
  A stayed the safety net and was not needed. `alloc;end;fails;0`.
- Install: `handover`, `[SAFEBOOT];apply;ok;bytes;1859888;ms;10733`, the official build (Dec 6) came up and reached
  WiFi and the gateway server. No panic, no backtrace.

## Next

1. Merge `feat/au-s3-nopsram` into `fork-dev` (operator), then `fork-nightly` (operator). Until then Helmut's next AU
   runs the official code without C and can fail with `nomem` again.
2. Before C reaches DK5EN-98 with a nightly: watch the first gateway CHECK.
3. Optional: ask Helmut for the PSRAM chip marking next to the S3 (missing chip vs. failed init).

## Follow-ups (not in this campaign)

- W1 advisor nits deferred: `classicTarget` in `fwDryDeferOk` no longer decides (dead parameter, kept to name the
  target at the call site); no test pins that the call site passes `psramFound()`; `[AU];hm;us` includes the serial
  time of the first map, not only the heap walk.
- W2 advisor nit: `data-blepause` uses `AU_BLE_PAUSE != 0` as the classic flag, the job `FWNET_CLASSIC_TARGET`; they
  differ only in a `-DAU_BLE_PAUSE=0` build on a classic board with PSRAM.

- Supreme PSRAM: if Helmut's boot line shows `found;0`, check whether the unit has PSRAM at all.
- Upstream PR of A/B/C after Helmut's log.
