# Campaign AU-33: give the T-Deck its internal RAM back

Branch `fork-dev`, start `b1ee3510` (AU-32 committed). Status: **wave 0 next**. Approved by the operator 2026-12-11.
Wave-start snapshot: HEAD `b1ee3510`, `git status` clean except this doc.

## Bottom line

- A T-Deck must be able to check, download and apply an update **with a phone linked**, at field heap. AU-32 helps
  only when no phone is linked (the plain BLE pause yields to a phone).
- The fix is to move internal-RAM consumers to PSRAM on every board where PSRAM is found at runtime, with an
  internal fallback. Lever 1 is the NimBLE host memory, lever 2 the large static arrays.
- The same RAM fixes TD-37 (message-trim floor at 40 KB, T-Deck lives at 25-41 KB).

## Trigger

- Field T-Deck, `v4.41a.12.07`, `chan;dev`: every CHECK refused right after boot,
  `[AU];refuse;lowheap;ifree;19792;iblk;7668` and, after a reboot, `ifree;22560`. Floor `FWNET_MIN_IFREE_PSRAM`
  24000 (`src/esp32/fw_update_net.cpp:171`). Log: `~/Desktop/error.txt`.
- Boot curve of that node (internal free): init 155 KB, after BLE 89 KB, after WiFi 47 KB, boot ready 36 KB, job start
  ~20 KB.
- AU-32 (`b1ee3510`) pauses an idle NimBLE stack on the T-Deck: bench DK5EN-14 frees 45 KB and passes check, download
  and apply at field heap. Bench summary `tools/bench/runs/harness/au32-tdeck-bench-20261211.summary`.
- Still failing (AU-33): phone linked + field heap -> `[AU];task;nostack;iblk;12276` (no 10 KB block for the job
  stack), console `check not started (busy or no WiFi)`, web `Reboot the node and try again`. Both texts are wrong for
  this case.

## Root cause

- Static internal RAM on the T-Deck grew from 212,712 B (2026-09-11) to 236,200 B (2026-11-22), +23.5 KB
  (`tools/resource_baseline.json`). Another ~15 KB went at runtime (App Link, audio and other services since
  October). The AU-13 floor was measured at 71 KB job-start free; today's field node has 20 KB.
- Largest internal DRAM symbols in today's `t_deck` build (`nm`, >= 1 KB): `nbrMatrix` 14,248, msgstore `s_entries`
  10,200, `audio` 10,096, `ringBuffer` 5,200, `g_cnxMgr` 3,800, `udpOutStore` / `phoneStore` / `phoneComStore` 3,072
  each, RM `s_sent` 2,976, `meshcom_settings` 2,664, RX park `g_slot` 1,072, msgstore `s_tomb` 1,024.

## Facts that shape the design

- S3 framework (arduino-esp32 2.0.17 / IDF 4.4): `CONFIG_SPIRAM_USE_MALLOC 1`, `CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL
4096`. Every malloc above 4 KB already lands in PSRAM; internal RAM is consumed by statics and by allocations
  below 4 KB.
- `CONFIG_SPIRAM_ALLOW_BSS_SEG_EXTERNAL_MEMORY` is not set: `EXT_RAM_BSS_ATTR` is not available. A static array
  moves only by becoming a boot-time allocation (`heap_caps_malloc(MALLOC_CAP_SPIRAM)`, internal fallback).
- `CONFIG_SPIRAM_ALLOW_STACK_EXTERNAL_MEMORY` is not set, and the DOWNLOAD job writes flash (cache off, PSRAM
  unreadable): **the job stack stays internal**.
- NimBLE-Arduino 2.2.3 (`platformio.ini:2418`) has `CONFIG_BT_NIMBLE_MEM_ALLOC_MODE_EXTERNAL`
  (`src/nimble/esp_port/port/src/esp_nimble_mem.c`): SPIRAM only, no fallback. A board whose PSRAM is not found
  (Helmut's Supreme, AU-31) would lose BLE. So the patch makes it **PSRAM first, internal fallback**
  (`heap_caps_malloc_prefer`), through the existing `tools/nimble_patch.py`.
- How much of the 45 KB the AU-32 pause frees sits in the NimBLE mempools (vs host task stack, controller, C++
  objects) is unknown: wave 0 measures it.
- The pre-TLS floor stays 24000: the AU-32 bench measured the TLS internal peak at ~13 KB (gate 49,588 -> min
  36,272).

## Operator decisions (2026-12-11)

- PSRAM moves on **every board where PSRAM is found at runtime**, internal fallback otherwise (not T-Deck-only).
- Wave 2 (audio object, output stores, `ringBuffer`) **only if wave 0/1 numbers show it is needed**.
- Implementation via `/orchestrate-waves`, commits per wave on `fork-dev`.

## Waves

| Wave | Content                                                                                                                                                                                                                                                                                                                                                                                                                                      | Files (owner)                                                                                                                                                                                                                              | Gate                                                                                                                               | State   |
| ---- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ | ---------------------------------------------------------------------------------------------------------------------------------- | ------- |
| 0    | Measure and scout, no code commit. (a) DK5EN-14 internal heap per boot stage, phone linked and not. (b) Throwaway build with NimBLE mempools in PSRAM: KB back at boot and with a phone linked. (c) Scout per candidate buffer (`nbrMatrix`, msgstore, `audio`, output stores, `ringBuffer`): ISR or flash-op access, all users, host/nRF52 builds. (d) Remaining runtime consumers (App Link, audio task) by switching features off         | orchestrator + scout                                                                                                                                                                                                                       | KB per lever written into this doc                                                                                                 | pending |
| 1    | Four disjoint writers. **A**: NimBLE mempools PSRAM-first with internal fallback via `tools/nimble_patch.py`. **B**: `nbrMatrix` storage in PSRAM when found, internal fallback; nRF52 and host builds unchanged. **C**: msgstore entries and tombstones on the heap, same rule. **D**: AU-33 texts: own token for `task;nostack`, console says not enough RAM with a phone linked, the web page drops "Reboot" where a reboot does not help | A: `tools/nimble_patch.py`, `platformio.ini`. B: `src/nbr_matrix.*`. C: `src/msgstore.*`. D: `src/esp32/fw_update_net.cpp`, `src/command_functions.cpp` (update block), `src/web_functions/web/mcau.js`, `src/web_functions/au_ui_state.h` | Each writer adds a regression test (fallback path, text tokens). Orchestrator reads the diff, runs `tools/regression.sh --changed` | pending |
| 2    | Only if needed: `audio` object and output stores to PSRAM (writer E); `ringBuffer` only if the scout clears it                                                                                                                                                                                                                                                                                                                               | T-Deck audio file, byte-FIFO files                                                                                                                                                                                                         | as wave 1                                                                                                                          | pending |
| 3    | Proof: full host gate `tools/regression.sh --stage 1,2`; `tools/resource_baseline.json` refreshed (internal RAM down); bench matrix on DK5EN-14: the AU-32 matrix plus **phone linked at field heap: check, download, apply pass**, download with BLE up while flash is written, `ble_stress.py burst`; PSRAM-not-found fallback (INSTRUMENT forced fail or Supreme); T-Beam idle heap (classic unchanged)                                   | orchestrator                                                                                                                                                                                                                               | Bench summary in `tools/bench/runs/harness/`                                                                                       | pending |
| 4    | Docs: BACKLOG (AU-33, TD-37), `docs/RESUME.md`, this doc; set the TD-37 floor from the new baseline (operator)                                                                                                                                                                                                                                                                                                                               | orchestrator                                                                                                                                                                                                                               | prettier                                                                                                                           | pending |

## Risks to cover on the bench

- NimBLE pools in PSRAM while flash is written with a phone linked (cache off, PSRAM unreadable): the most likely
  crash. Test: download with the phone held by `ble_cycle.py --hold`.
- Fallback when PSRAM is not found: allocation path tested on the host; on hardware an INSTRUMENT forced-fail switch
  or the Supreme.
- nRF52 and classic ESP32 keep their layout: stage 1 RAM gate.
- Buffers touched from an ISR or during a flash operation stay internal (wave 0 scout decides).

## Bench setup (verified 2026-12-11)

- DK5EN-14 (T-Deck Plus) on USB, port by serial `E0:72:A1:AD:65:E0`; net console 2323 without password
  (`tools/mc_console.py`, `password=""`). The AU job may shed the console session: the USB capture
  (`tools/bench/serial_capture.py --dtr`) is the source of truth.
- Phone simulator: `tools/bench/ble_cycle.py` (hold / cycle), `tools/bench/ble_stress.py burst` (its INA226/BLED
  FAIL on the T-Deck is a tool expectation, not a defect).
- Field heap: INSTRUMENT build, `--heapeat 28` brings job-start internal free to ~18-20 KB (field level).
- Downloads on the dev channel stage `v4.41a.12.10`; switch back with `--updchan prod`, drop with `--update forget`.
- DK5EN-14 currently runs official `v4.41a.12.10`, prod channel, nothing staged.

## Redirect after wave 0 (operator, 2026-12-11)

- **Drop the phone for the update.** S3 TLS jobs with a phone linked disconnect it cleanly (no re-advertising,
  terminate, wait for the disconnect), then run the plain pause that AU-32 proved. Never deinit with a link up (that
  panicked the S3). Classic ESP32 keeps its guard path.
- **Header "Bluetooth off" frees the stack for real** (TD-30 toggle, `--ble off`, T-Deck Pro UI): stop the stack
  (drop a linked phone first), stay down until "on"; boot with BLE off does not start the stack; the AU resume honours
  `node_bleon`.
- **Granular RAM logging** (INSTRUMENT image for the field node): heap mark per boot step, per firmware task creation
  (name, stack, heap before/after), audio play start/end, SD map compose, map tab open/close; early marks buffered
  and replayed by a console command.
- PSRAM moves (`nbrMatrix`, msgstore) and wave 2 wait for the field node's log.

Wave 1 file ownership:

| Writer       | Files                                                                                                                                                                                                                                                                                                                                                                                      |
| ------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| X (BLE)      | `src/esp32/esp32_main.cpp` (BLE section only: `bleStackStart`, `esp32BlePause`/`Resume`, `esp32SetBleEnabled`, boot BLE start), `src/esp32/fw_update_net.{cpp,h}` (job pause block), `src/fw_update.h`, `test/test_fw_update`, `test/test_ext_reg`, `src/web_functions/web/mcau.js`, `src/web_functions/web_assets.h` (regen), `test/test_web_diff/corpus` (only if the regen requires it) |
| Y (heap log) | new `src/instrument_heapmark.{h,cpp}`, `src/t-deck/tdeck_main.cpp`, `src/esp32/esp32_audio.cpp`, `src/t-deck/tdeck_sdmap.cpp`, `src/t-deck/lv_obj_functions.cpp` (hooks only), `src/command_functions.cpp` (INSTRUMENT block only), its own native test                                                                                                                                    |
| Orchestrator | one-line heap-mark hooks in `src/esp32/esp32_main.cpp` setup, `platformio.ini`, goldens, suite inventory, docs                                                                                                                                                                                                                                                                             |

## Results

### Wave 0 (2026-12-11, partial; waiting on operator)

- **Bench vs field, internal free heap (B):**

  | Mark                | Field T-Deck (`t_deck`, 12.07) | DK5EN-14 (`t_deck_plus`, INSTRUMENT `b1ee3510`) |
  | ------------------- | ------------------------------ | ----------------------------------------------- |
  | init                | 155,212                        | 149,844                                         |
  | after BLE           | 89,172                         | 117,408                                         |
  | after WiFi          | 41,120                         | 70,236                                          |
  | boot ready (mdns)   | 36,396                         | 64,892                                          |
  | AU job start (chk0) | 17,676-20,660                  | 48,404 (phone linked)                           |

- **The field deficit is not on the bench.** DK5EN-14 passes CHECK with a phone linked (`ble;pause;skip;phone`, gate
  ok at 49,776). A linked phone costs ~1.5 KB. Log `tools/bench/runs/harness/au33-w0-A-usb.log`.
- **The 28 KB gap opens before the BLE mark**, so it is board, settings or SD content of the field node, not WiFi,
  BLE or the AU job. The two env configs are identical except the board define (`variants/t_deck*/platformio.ini`,
  `lv_conf.h`). LVGL already allocates from PSRAM (`LV_MEM_CUSTOM_ALLOC ps_malloc`). Persisted messages load only
  under `T_DECK_SPIFFS`; `loadPosPersistence()` runs only on command. Cause not found yet.
- **Plan critic (Opus, 2026-12-11), accepted points:**
  - Lever 1 (NimBLE pools) has a small ceiling: most NimBLE host pools are static `.bss` arrays (`ble_hs_conn.c:34`,
    `ble_gattc.c:423`, ...), only msys (~1.2 KB), transport and gatts tables follow `nimble_platform_mem_malloc`;
    the controller memory does not move. Writer A is dropped unless a measurement shows > 5 KB.
  - B needs `src/gw_udp_ring.h:29` (extern) and an early allocation call in `src/esp32/esp32_main.cpp` setup before
    any task; readers rely on zeroed state before `nbrInit()` (lazy, `lora_functions.cpp:1344`). Orchestrator
    hotspot.
  - C: `memset(s_entries, 0, sizeof(s_entries))` (`msgstore.cpp:321`, `:324`) silently breaks once the tables are
    pointers; `s_capblocked` (`:31`); nRF52/host have no `heap_caps`.
  - Shared helper `mcPsramCalloc()` (PSRAM when found, else internal; nRF52/host calloc) written by the orchestrator
    before wave 1, so B and C do not each write one.
  - D also touches `src/fw_update.h:966-1099` (token predicates), `src/web_functions/web_assets.h` (generated by
    `tools/gen_web_assets.py`), `tools/webgui_au_test.js`, `test/test_au_ui_state`, `test/test_fw_update`,
    `test/test_web_diff` corpus. `fwNetStart()` returns a bare bool; `nostack` sets no err token
    (`fw_update_net.cpp:2262-2281`).
  - Classic T-Beam has PSRAM (`BOARD_HAS_PSRAM`, `variants/ttgo_tbeam*/platformio.ini:48-49`): the operator decision
    "every board with PSRAM found" includes it; wave 3 checks its idle heap goes up, not "unchanged".
  - Cache-off risk test = `ble_stress burst` (group 9999 only) during the DOWNLOAD flash write, not an idle link.
  - Writers run no `pio` except `pio test -e <own native env>` through the lock wrapper; bench runs are orchestrator
    only, `identity_guard.py` and `lsof` first, 2 dBm, `MC_AU_DEV_CHANNEL=1`.

### Wave 1 (2026-12-11, committed)

- **Root cause of the field gap found (bench, `[HMARK]` heap marks):** with sound on (`--mute off`) the I2S driver
  stays installed for good: `audio_i2s_install()` (`src/esp32/esp32_audio.cpp`, 8 x 1024 DMA frames) costs 37,124 B
  internal heap (60.8 KB -> 23.7 KB free, the field picture); `--mute on` returns 33,448 B. Muted nodes (the bench node)
  uninstall at init. Fix (writer Z): driver only while a sound plays, released after 3 s idle (`AUDIO_I2S_IDLE_MS`).
- Other boot costs on DK5EN-14: audio task stack 16,384 B, BLE stack 45,196 B, WiFi 37,424 B, network services
  15,688 B; LVGL, SD map, UI build cost < 1 KB internal each (they use PSRAM).
- **F1 bench:** phone held + CHECK: `ble;drop;phone;ok;ms;51`, pause, gate ok at 90,968, tag, resume ok. Phone held +
  `--heapeat 28` (field heap): drop, pause, gate ok at 59,944, tag, resume ok (ifree after resume 16.9 KB).
- **F2 bench:** `--ble off` 53.4 -> 101.6 KB internal free (+48 KB, `enabled;0;stack;down`), `--ble on` resume ok
  (-44.9 KB).
- Advisor (Opus): rework M1 nRF52 INSTRUMENT include, M2 mark lines allocate (`Print::printf` >= 64 B), M3 BLE-off on
  the loop task can exceed the 5 s task watchdog, M4 AppLink `isPhoneReady` blocks the drop, M5 "on" during a job is
  lost, M6 `tools/webgui_au_test.js` D13; S7 classic hint, S8 stack stays up after a timed-out off, S9 ring evicts the
  boot marks, S10 `boot:init` under `!bDisplayLog` (fixed by the orchestrator). Rework writers R1 (BLE) and R2 (marks).
- Second advisor pass: rework 1 classic AppLink rings detached by the BLE stop, 2 I2S install result ignored, 3 retry
  budget of a deferred "on", 4 silent lock timeout; fixed by the orchestrator, regression test
  `test_wiring_review2_rings_i2s_retry` (each fix reverted alone turns it red).
- Gate `tools/regression.sh --changed`: 5,053 Unity ok, 2,377 pytest, webgui 137 checks, all board links; suite
  inventory regenerated. Final bench: `tools/bench/runs/harness/au33-w1-bench-20261211.summary`.
- **Next:** debug image (env `t_deck`, INSTRUMENT) for the field node to confirm the audio cause on his unit; full
  host gate `--stage 1,2` before a release; PSRAM moves (`nbrMatrix`, msgstore) only if the field log still shows a
  gap. Follow-up candidates: suppress sounds while an AU job runs; data-blepause attribute now unused
  (`web_functions.cpp`); `--heapmarks` help line on nRF52 INSTRUMENT prints nothing.

## Closed (2026-12-11)

- **Field-confirmed:** the owner of the reporting T-Deck checked the update; the sound (I2S driver kept installed)
  was the cause. Released in `v4.41a.12.11`, upstream PR #1403 (closes #1402). BACKLOG rows AU-32 and AU-33 moved to
  `archive/backlog-closed-20261206.md`.
- **Not done, not needed:** PSRAM moves (`nbrMatrix`, msgstore) and wave 2.
- **Left as follow-up candidate:** suppress sounds while an Auto Update job runs.
