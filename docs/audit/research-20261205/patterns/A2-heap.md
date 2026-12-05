# A2 heap: memory leaks, fragmentation, exhaustion, RAM budget

Measurement method the project settled on (used by A2-09, A2-17, A2-18, stated once here):

- API: `heap_caps_get_free_size`, `heap_caps_get_minimum_free_size` and `heap_caps_get_largest_free_block`, each with `MALLOC_CAP_INTERNAL`, not `MALLOC_CAP_8BIT` (8BIT includes PSRAM). On nRF52: `dbgHeapTotal()/dbgHeapUsed()` plus a largest-block probe (not `sbrk` arithmetic).
- Log three figures (free, minimum, largest block), for internal RAM and, on PSRAM boards, separately for PSRAM, at boot per service, on a periodic tick and at every gate decision.
- Baseline: release image only (plain INSTRUMENT is allowed for trend, never the heapwatch table), idle heap after boot per RAM class, tolerance 3072 B below baseline fails; static baseline per linker region (`dram0_0_seg`, `iram0_0_seg`) in CI, fail on missing baseline.
- Compare against the previous commit measured the same way, after a fresh reboot, with the same web/BLE/log state.

## Part 1: patterns

### A2-01 Retained per-event state that grows or never shrinks
- Home: §2.2 Dynamic Memory Allocation Without Free
- Status: extends (§2.2 looks for a missing `free`; the recorded heap defects were retained containers, not leaks)
- Rows: 28 | Yield: high
- Evidence:
  - TD-20 (L85 census-heap): RAM-only copy of every message, 77.5 KB to 21.9 KB free, WiFi lost twice.
  - TD-22 (L87): about 650 B internal RAM per bubble, tab count uncapped.
  - H1 (L21) / TD-03 (L45): rendered list never trimmed while the model is capped.
  - G04 (L11): up to 5,000 String blocks on internal heap, PSRAM telemetry looked healthy.
  - 5b1e1da8/TD-20 (L183): about 250 messages exhausted heap, 124 B DMA allocs failed.
  - MC5-W3 test_nbr_report (L254): full edge pool must evict oldest edge, pinned by test.
- Draft:
  - **Container that grows per event and is released only by reboot:** the project's recorded heap defects were mostly retained state, not a missing `free`. A `std::vector`, ring or list appended per received message with a cap far above the heap (`persisted_msgs`, cap 1000 against a ~65 KB heap, TD-20), a per-tab model with an uncapped tab count (TD-22), or a second copy of data kept "for a file path" that was never compiled (`T_DECK_SPIFFS` undefined, TD-20). *Check:* for every container, vector, list, map and cache, name its cap, the cap's byte cost against the smallest board's idle heap, who shrinks it and what happens at the cap (evict oldest, LRU, refuse). Flag any container whose only drain is reboot, and any writer with no reader (grep the reader; a dead staging buffer is a defect). Prove with a harness that injects N messages and reads free heap and largest block, expect a plateau (TD-20 bench drain: plateau 41.6 KB).
  - **Model capped, view not:** a data model trimmed to 50 entries while the widget or view list that renders it is only appended to (H1/TD-03: 2.3 to 2.8 KB PSRAM per message, 121 rendered against 50 in the model; the evidence disappears on a tab switch that rebuilds the view). *Check:* every cap on a model has a matching trim of every derived structure (widgets, indices, caches); inject past the cap and count live objects, not model entries.
  - **Bounded cache and pool eviction rules:** a fixed pool or cache must define which entry is evicted and which is never evicted (full edge pool evicts the oldest edge, not one touching row zero, MC5-W3; LRU victim never the active tab, TD-22; cache key must include every selector such as the set index, TD-09). *Check:* a unit test per pool that fills it past capacity and asserts the victim.
- Grep:
  - `std::vector|std::deque|std::list|push_back\(|emplace_back\(` in `src`; for each hit find the cap constant and the shrink site.
  - `grep -nE 'std::string|std::vector|std::map' src` -> 25 hits in the census (vectors of `MsgBubble`, bounded by TD-22/TD-35 caps; 0 `std::map`).
- Flags/tools: none; heap trend under message injection (see A2-27).

### A2-02 Per-init or per-cycle orphan: a resource created twice, one handle lost
- Home: §2.2 Dynamic Memory Allocation Without Free
- Status: extends (§2.2 has no "handle overwritten on re-init" class)
- Rows: 10 | Yield: high
- Evidence:
  - AU-20 (L89 census-heap): `ble_hs_flow_init` and `_startup` both create the timer on one handle, 50 B lost per init.
  - AU-20 (L59): about 50 B leaked per NimBLE init, fragments heap; 100-cycle bench flat after fix.
  - AU-20-method (L279): static read judged an uncompiled `#if` branch; no control run existed.
  - AU-17c (L81): heap right after BLE resume 3-7 KB below job start, per-check leak unverified.
  - AU-19 (L90): forced deinit/init panicked in the NimBLE host task on the second cycle.
- Draft:
  - **Init called twice on the same handle:** a library init path creates a timer, mutex, queue or task into a handle that already holds a live object; the first object is orphaned and deinit frees only the second (NimBLE `ble_hs_flow_timer`, ~50 B and one heap block per BLE pause/resume cycle, largest block fell 14 KB over 100 cycles, AU-20). A per-cycle leak of a few bytes is invisible to a total-free gauge but shows as a falling largest block. *Check:* for every start/stop, pause/resume, connect/disconnect or reconnect cycle, run a forced-cycle driver (100 cycles) and fit the slope of free heap and largest block; require slope ~0 (AU-20: 1.00 to 0.00). Include a control run that does not cycle, so the slope is tied to the cycle (AU-20-method).
  - **Verify the compiled branch:** an RCA that reads a dead `#if` branch blames the wrong code (AU-20: `CONFIG_NIMBLE_STACK_USE_MEM_POOLS` defaults 0, the pooled branch was not compiled). *Check:* before judging a library allocation path, resolve the enclosing `#if` chain against the real `sdkconfig`/`nimconfig.h`.
  - **Deinit/init cycles on a host task:** a forced deinit can panic on the second cycle (AU-19). *Check:* cycle test of at least 100 pauses on every platform that is allowed to pause, not only the one the feature was written on.
- Grep:
  - `grep -nE 'xTaskCreate|xTimerCreate|esp_timer_create|lv_timer_create' src` -> 17 sites in the census; for each, find the matching delete and whether a second create can run before it.
  - Vendored libraries: `grep -rn 'esp_timer_create\|xSemaphoreCreate\|xQueueCreate' <lib>` and look for a handle assigned without a prior `NULL` check.
- Flags/tools: ESP-IDF heap tracing (`heap_trace`), `tools/bench/heaptrace.py` shadow table, forced-cycle bench driver.

### A2-03 Allocation not released on every path (leaks on error, per-view and partial-failure paths)
- Home: §2.2 Dynamic Memory Allocation Without Free
- Status: extends (§2.2 names error paths; add the per-request handler leak, partial-failure cleanup in libraries, and the census method)
- Rows: 12 | Yield: medium
- Evidence:
  - WEB-SPECTRUM-LEAK-01 (L38): `new uint16_t[33]` never freed, about 5 KB per page view.
  - up#1268 (L192): `new[]` freed in the serial path, not in the web path.
  - mbedtls#3 (L155): second malloc fails, first input buffer leaked, up to 1600 B per failed call.
  - CEN-1 (census-heap L111): 34 sites, about 20 judged, 0 leaks, every return frees.
  - CEN-23 (L133): about 28 `heap_caps_*` sites in the AU job, partial failure frees the successful ones.
- Draft:
  - **Same buffer, two exit paths:** a function allocates, one path frees, the other returns early or is a different caller (spectrum scan buffer freed on the serial path, leaked on the web path, about 5 KB per page view and unzeroed, so a failed scan drew uninitialised heap: WEB-SPECTRUM-LEAK-01, up#1268, 28eb83bf). A request handler that leaks per page view leaks without any attacker, and with one it is a remote DoS. *Check:* for every `malloc/calloc/new/new[]/heap_caps_*`, list every `return`, `break`, `goto`, `continue` and early `if (!ok)` between allocation and release; every path frees or hands off ownership. Pattern that passes: single-owner scratch block, "free before every return point", pointer published only after zeroing.
  - **Partial failure in multi-allocation functions:** when the second of two allocations fails, the first is leaked (mbedtls#3 `esp_aes_process_dma_ext_ram`, up to 1600 B of internal DMA RAM per failed call; fix: `ret = -1; goto cleanup`). The failing branch is the one that runs exactly when heap is short, so the leak deepens the shortage. *Check:* in vendored and patched libraries too, read each allocation sequence and confirm every failure branch frees what the earlier statements took (AU job: partial failure frees successful blocks before returning "nomem", CEN-23).
  - **Census rule:** a clean census still needs the method. List all allocation sites, judge each for single owner and all-path release, and record the count (project census: 34 sites, about 20 judged, 0 leaks).
- Grep:
  - `grep -nE '\b(malloc|calloc|realloc)\(' src` -> 35 / 5 / 3 (realloc: 0 real sites); `strdup(` -> 0.
  - `grep -nE 'ps_malloc\(|ps_calloc|heap_caps_(m|c|re)alloc' src` -> 67 (about 28 in `fw_update_net.cpp`).
  - `grep -nE '\bfree\(|heap_caps_free' src` -> 70; `grep -nE '\bdelete(\[\])? ' src` -> 31 (8 real, rest comments).
  - Counts are for `src/` without vendored trees (618 files).
- Flags/tools: `-fsanitize=leak` on native Unity envs, `-Wunused-result`, cppcheck `memleak`/`resourceLeak`, ESP-IDF `heap_trace` for the on-target check.

### A2-04 Handles and object lifetimes beyond malloc: timers, tasks, mutexes, sockets, files, event data
- Home: §2.2 Dynamic Memory Allocation Without Free
- Status: extends (§2.2 covers `malloc/new` only)
- Rows: 8 | Yield: medium
- Evidence:
  - up#1102 3.11 CONC-19 (L331): live mutex handle overwritten by a new mutex, old one leaked.
  - ram-opti T4 (L270): `new HeaderEventData` freed only in the event callback, leaks if the widget dies first.
  - MEM-03 code-review (L220): repeated `new SDWrapper()` with unverified lifecycle.
  - CEN-21 (L131): 17 timer/task sites, reset-or-create single handle, no leak.
  - CEN-22 (L132): Preferences, HTTPClient, WiFiClientSecure, files all paired with end/stop/close.
  - FH-heap (L63): ring free raced the producers.
- Draft:
  - **Handle overwritten, or release tied to one event:** a mutex, queue, timer, socket or session handle is assigned over a live one (`stopNetConsole` created a fresh mutex without owning the old one), or a heap object is freed only in a callback that may never fire (event data freed in `LV_EVENT_DELETE`, leaks if the widget is destroyed first; `new SDWrapper()` on each mount). *Check:* for each handle variable, find every assignment; each assignment is preceded by a release or a `NULL` check. For each object whose release lives in a callback, name the path where the callback does not run, and prefer a static pool.
  - **Each handle class has its pairing:** `Preferences begin/end`, `HTTPClient.end()`, `WiFiClientSecure::stop()`, file `close()`, `vTaskDelete` on every branch of a per-connection task, one-shot timers that delete themselves (all confirmed paired in the census, CEN-21, CEN-22; `prefs.begin()` result ignored at `blocked_calls.cpp:378`, CEN-24). *Check:* make the pairing list per handle type and tick every create site; confirm `begin()` results are checked before use.
  - **Lazy blocks released while producers still run:** freeing a ring or buffer while the producing task is live races the free (FH-heap: byte_fifo ring free raced the producers, fixed with a portMUX and free ordering). *Check:* release only inside the same mutex or critical section that producers take, and null the pointer before freeing.
  - **`new[]` released with `delete`:** census found 5 `delete[]` sites all matching `new[]` and 0 mismatches (CEN-9); keep as a standing check.
- Grep:
  - `grep -nE 'xTaskCreate|xTimerCreate|esp_timer_create|lv_timer_create' src` -> 17.
  - `grep -nE '\bnew [A-Za-z_]+(\[|\(|;| \{)' src` -> 17; `grep -nE '\bdelete(\[\])? ' src` -> 31 (8 real). Compare `new X[` against `delete X` (not `delete[]`).
  - `grep -nE 'HTTPClient|WiFiClientSecure' src` -> 19 hits, all in `fw_update_net.cpp`; `.end()` -> 108 hits.
- Flags/tools: cppcheck `mismatchAllocDealloc`, `-fsanitize=address` on native envs.

### A2-05 Arduino String and variable-size allocation in recurring paths
- Home: §2.1 Heap Fragmentation from Arduino String
- Status: extends (§2.1 lists `String` and `reserve()`; add by-value parameters, global String tables, per-row temporaries, containers per parameter, the cost per frame and the measured census)
- Rows: 30 | Yield: high
- Evidence:
  - AU-17d (L82): `web_header += c` per character gave largest block 20-39 KB on a 67 KB heap.
  - STAB-04 (L250): JsonDocument per EXTUDP, `decodeAPRSPOS(String)` copy, per-TX `CheckGroup(String)`.
  - R2-04 (L339): about 14 malloc/free per RX frame, Arduino String has no SSO.
  - CEN-10 (L120): about 696 `String` mentions, by-value `String` params called per received frame.
  - CEN-20 (L130): only 10 `reserve()` calls in 618 files.
  - R3-14 (L209): global `aprsMessage` holds six String members forever.
- Draft:
  - **Per-packet and per-render String:** every non-empty Arduino `String` mallocs (no SSO), `+=` reallocs, and a `String` returned or passed by value copies. In an RX path that runs per frame this is 10 to 14 allocations per frame (`buildAx25`, `charBuffer_aprs` returning `String`, `SendPong(String,..)`, `SendAckMessage(String dest_call,..)`, `decodeAPRSPOS(String)`, `htmlEscape(String(v.call))` inside a table-row `printf`). The recorded cost is a lower largest-free block that lwIP, DMA and TLS need (RCA DK5EN-14, AU-17d). *Check:* list every function on the RX, TX, relay, web-row and log paths; flag `String` parameters by value, `String` return, `String +`/`+=` in a loop and `String` locals; replace with `const char*`/`char[N]`+`snprintf` or `const String&` as the interim. Count allocations per frame in a heap trace; the target is 0 on the RX hot path.
  - **Long-lived small blocks from global String tables:** 150 to 170 global `String` objects (`strPARM/ID/UNIT[10][5]`, `strCountry[17]`, `HardWare[36]`) are small blocks created at arbitrary times after large transients; each costs a heap block plus `.bss`. *Check:* literal tables become `const char* const[]` in `.rodata`; long-lived global `String` that is rebuilt (`strTelemetry`, `strSOFTSER_BUF`) gets `reserve()` once or becomes a fixed buffer.
  - **Growth without `reserve` or initial size:** `web_header += c` (10+ reallocs per request), `htmlEscape` grows per entity, `urlEncode` has no reserve, `NimBLEAttValue` allocated 20 B then realloc-grown to 300 B on the first long frame (fix: `CONFIG_NIMBLE_CPP_ATT_VALUE_INIT_LENGTH=300`, repeated in every env that replaces `build_flags`, 71705b36). *Check:* each growth loop has a `reserve(max)` or a fixed buffer with a cap; each library growth constant (initial length) is set in every environment, check with the effective-ini golden.
  - **Conversion to `char[]` exposes latent bugs:** the String-to-array rewrite of `aprsMessage` surfaced an unbounded payload loop (340-byte frame SIGABRT), a never-cleared `msg_source_call` and a read past the terminator (R2-04). *Check:* every String-removal diff gets a bounds review and a fuzz/corpus run, not only a heap measurement.
  - **Other recurring variable-size allocations:** per-step `new uint16_t[33]` in a sweep, `std::vector<char>` per URL-decoded parameter (CEN-8, CEN-12). *Check:* replace by one static array or a stack span where the maximum is small and known.
- Grep:
  - `grep -nE '\bString\b' src` -> 696 hits (hot files: `web_functions.cpp` 109, `t-deck/lv_obj_functions.cpp` 101, `loop_functions.cpp` 47).
  - `grep -cE '\+= '` -> 388; `grep -nE 'String\(' src` -> 341; `grep -n 'reserve(' src` -> 10.
  - `grep -nE '\(String [a-z_]+[,)]' src` (by-value String parameters; obviously correct, not counted in the census).
- Flags/tools: heap trace allocation counter per frame; `-Wpedantic` does not help, use the grep above and a per-frame allocation budget test.

### A2-06 Hidden allocation in logging and formatting starves small fixed pools
- Home: §2.1 Heap Fragmentation from Arduino String
- Status: new
- Rows: 10 | Yield: high
- Evidence:
  - N-18 (L140): per-log-line heap allocations starved the BLE stack during phone connection.
  - up#1102 1.2 (L199): `Print::printf` mallocs above 64 B; heap wear stopped BLE connect (0x3e).
  - printfdeb row (L84): NimBLE `MSYS1_BLOCK_COUNT=4` left without mbufs, node ignored `CONNECT_IND`.
  - setlog-F4 (L14): `getTimeString()` mallocs a String per log line, 2-4 per frame.
  - F3-25 (L247) is the String sibling; SEC-02 fix (workflow-notes L372): `printf("%s", preformatted)` introduced the malloc.
- Draft:
  - **Log formatter that allocates:** `Print::printf`/`Serial.printf` formats into a 64-byte stack buffer and `malloc`s for longer output (nearly every log line); re-formatting an already formatted string with `printf("%s", buf)` made a security fix (SEC-02) allocate on every log line and starve the NimBLE mbuf pool (`MSYS1_BLOCK_COUNT=4`): the node stopped answering `CONNECT_IND`, the central saw 0x3e, and no out-of-memory message was printed. A `getTimeString()` returning `String` adds 2 to 4 allocations per frame. *Check:* on every hot path (RX done, relay, BLE callbacks), find each `printf`, `Serial.printf`, `String` helper and `std::string` use; require `snprintf` into a stack buffer plus `Serial.write(buf,len)`; require the allocating overload to be impossible on the hot path. Confirm the size cliffs of the project's own formatter (`loc_buf[600]` above which it mallocs, `nformat[300]` truncates the format string, F3-10, SL-00).
  - **A transient allocator starves a small fixed pool, not the heap:** NimBLE mbufs, lwIP pbufs and DMA descriptors come from small fixed pools; a steady stream of short allocations on the shared heap can leave them empty while total free heap looks fine. *Check:* identify which pools the radio/BLE/WiFi stack uses, read their sizes, and check nothing on the log/RX path allocates; verify the pool actually used before patching (NB-F5: the patch blamed the 4-block msys pool while the mbuf came from the ACL pool).
  - **Dropped log line without trace:** a log longer than 600 B needs `malloc(len+1)`; on `NULL` the line is dropped and nothing counts it (census-silent). *Check:* every drop path increments a counter that the STAT line prints.
- Grep:
  - `grep -nE 'printf\("%s"|Serial\.printf|\.printf\(' src` in hot-path files; `getTimeString\(\)` (75 call sites per R3-09).
- Flags/tools: heap trace counting allocations per received frame; `-Wformat-nonliteral`.

### A2-07 Unbounded allocation or growth driven by external input
- Home: §4.3 Unbounded Input from External Interfaces
- Status: extends (§4.3 covers buffer bounds; add heap growth, count-then-parse caps, fixed pools shared with peers)
- Rows: 14 | Yield: high
- Evidence:
  - CA-webheader (L9): `String web_header` concatenates unbounded HTTP request data.
  - CEN-13 (L123): `String tmp_data += c` for up to 6 s of UART input, no length cap.
  - NET-07 (L363): `web_currentLine += c` unbounded, slowloris, heap exhaustion.
  - mbedtls#2 (L154) / MBED-2 (L165): unauthenticated certificate parse allocates about 100 KB.
  - G09 (L13): `malloc(f.size())` from an SD file size, lodepng adds `4*w*h`.
  - nimble#7 (L157): four Prepare Writes without Execute hold the 4-block mbuf pool for 30 s.
- Draft:
  - **Allocation sized or counted by the peer:** `malloc(file size)`, per-character `String +=` until a delimiter that a hostile peer never sends, one 16-byte node per 2-byte certificate item, or per-prepare-write mbufs. Pre-authentication and pre-verification allocation lets one peer starve the whole node (MBED-2: about 100 KB internal heap from ~5,000 empty names; mitigation: per-allocation cap 24 KiB, live total 128 KiB, `fw_tls_alloc_cap.h`). *Check:* for each external input (HTTP header line, UART, SD file, UDP datagram, BLE write, TLS record) name the maximum bytes the node will hold for it, per connection and in total, and where that cap is enforced before the first allocation. Test with a never-terminated line, a size field of `0xFFFFFFFF`, and a flood of tiny items.
  - **Shared fixed pool limited per peer:** msys mbufs, DHCP lease pools and prepare-write queues are small shared pools; cap entries per peer and per message, with a timeout (NimBLE `MAX_PREP_ENTRIES=2`, `QUEUED_WRITE_TMO=5000`; DHCP: random-MAC DISCOVER flood fills the pool, lwip#5). Settings that must exist in every build environment drift: eight ESP32 envs missed the prepare-write limits (NIMBLE-PREP-VARIANTS-01). *Check:* diff the effective build flags of every env for these limits.
  - **Cap on one path only:** only `web_header` was capped at 1023 while `web_currentLine` grew without a bound (NET-07); a `posrow++` had no cap against SD file rows (tdeck-F1). *Check:* find every accumulator in the same function, not only the one named in the report.
- Grep:
  - `grep -nE '\+= *c\b|\+= *char\(|\.concat\(' src` near `read()` loops; `malloc\([a-z_.]*(size|len)` where the size is not constant.
  - `grep -nE 'tmp_data|web_currentLine|web_header' src`.
- Flags/tools: fuzz harness with oversize and unterminated inputs; capped allocator hook (`fw_tls_alloc_cap.h` pattern).

### A2-08 A request needs one or two large contiguous blocks while total free heap looks fine
- Home: NEW SECTION "2.6 Heap Budget: Contiguous Blocks, Admission Gates and Measurement" (place after §2.5)
- Status: new
- Rows: 38 | Yield: high
- Evidence:
  - OTA-LOWHEAP-01 (L40, L93, L206): "Not enough free memory" after long uptime, fragmentation not exhaustion; S3 static RAM +21 KB unnoticed.
  - OTA-LOWHEAP-01g (census-heap L99): dry-run needs the 32 KB inflate dictionary as one block, largest block 22.5 KB.
  - OTA-LOWHEAP-01e (L97): total free flat 93-100 KB all night, largest block splits once, low-water falls to 2.9 KB.
  - OTA-LOWHEAP-01j (L102): two 16717 B mbedTLS record buffers are half the 66-69 KiB need.
  - AU-30 (L41, L66): job task stack created before BLE pause landed in the biggest block, 32 KB buffer missed.
  - formal F2/F3-F6 (L160, L161): any-fit model shows a partial reservation token loses the hole.
- Draft:
  - **Contiguity is the requirement, not the byte count:** TLS needs two simultaneous 16717 B record buffers plus handshake state (about 66-69 KiB for a download, 85-97 KB briefly), the post-download dry run needs a 32 KB inflate dictionary and an 11.4 KB decompressor as single blocks, a display sprite needs 25.6 KB. After hours of uptime lwIP, web sockets, TLS churn, String temporaries and NimBLE split the heap; total free stays flat while the largest block and low-water mark fall (V3: 86,004 to 61,428 first AU check; low-water 2.9 KB during the first download). *Check:* for every feature that allocates a block larger than ~8 KB or needs two of them at once (TLS, OTA staging, image decode, display buffers, inflate, LVGL arena), write down the block count and size, the board classes it can run on, and the measured largest block at that board's idle after hours of uptime. If the margin is below 2x, the design needs a reserved block, a per-job buffer taken at job start, a smaller buffer, or a fresh-boot path (Safeboot), not a threshold.
  - **Reservation instead of probing:** a gate that probes free blocks and then frees them is unsound if the memory is not held between probe and use (F2: record buffer 2 or the permanent object failed after the gate passed; F3-F6: a token covering only part of the job lets a tab or phone take the hole at redirect or TLS close). Shipped fix: one reserved 33,440 B per-job buffer (`fw_au_buf.h`) that holds both stock records and is lent as the dictionary, taken at job start; the vendored 4 KB-record TLS copy was removed because third-party TLS code was unacceptable upstream. *Check:* every large allocation of a multi-step job is taken (or its hole reserved) before step 1 and lent downward; the buffer-size constant is a function of the dependency (`fwAuBufLenFor()`), with a test that goes red when the stock record size changes (4429 to 16717).
  - **Static pool reservation moves the loser:** reserving heap for the job starves something else (tab plus phone plus TLS peak exceed the heap, F7/F8); the model shows the shape, not a fix. The budget must be stated (V3: permanent 132 KB + AU/TLS 74 + tab 8 + phone 6 + reserve 8 = 228 KB against about 225 KB usable). *Check:* write the peak budget per board class as a table and compare with the usable heap; make shrinking the TLS footprint or growing free heap the remedy, and do not lower the gate to make the job start.
  - **Admission rules during the large job:** serve 503 for web pages except the status endpoint, no WiFi scan, purge the cache, stop BLE (classic ESP32 pause frees about 25 KB), shed the TFT sprite. *Check:* list what runs during the peak and which allocations it makes.
- Grep:
  - `grep -nE 'heap_caps_(malloc|calloc|realloc)|MALLOC_CAP' src/esp32` and every block at or above 4 KB (`[0-9]{4,}` in an alloc size).
  - Gate sites: `heapGateEval|heapGateOk|fwNetHeapGate|twoRecBufProbe`.
- Flags/tools: heap trace of the peak on a hours-old node (not a fresh boot); TLA+ `heap_frag` any-fit model (archived) showed F1-F8; `MBEDTLS_SSL_MAX_CONTENT_LEN`/asymmetric buffer options of the SDK.

### A2-09 A heap gate measures the wrong quantity
- Home: NEW SECTION "2.6 Heap Budget: Contiguous Blocks, Admission Gates and Measurement" (place after §2.5)
- Status: new
- Rows: 22 | Yield: high
- Evidence:
  - AU-13 (L52, L77, L188): gate measured `MALLOC_CAP_8BIT`, which includes PSRAM, so it never refused.
  - AU-18 (L29, L57, L185): gate tested total free and one largest block >= 17000, mbedTLS needs two 16717 B buffers.
  - AU-18-rev (L58): probe must hold a job block during the probe and restore alloc-fail counters.
  - AU-D13 (L189): gate checked largest block only, passed at free 59832, heap minimum fell to 268 B.
  - AU-21 / 94cbfce9 (L320): `FWNET_MIN_FREE` is 0 on non-classic boards, gate passed at 86 KB.
  - AUUX-4 (L54): the live gate reading is false-negative because the job pauses BLE before the gate.
  - CEN-27 (L137): only the AU job is gated; web, config upload, ext-UDP JSON have no heap check.
- Draft:
  - **Wrong capability class:** a heap gate or monitor counted PSRAM (`MALLOC_CAP_8BIT` includes it) while TLS, lwIP and DMA allocate internal RAM, so a T-Deck with 4.6 MB PSRAM idle passed a gate while the internal heap was at 57-84 KB and the handshake needs about 56 KB (AU-13: TLS -32512, -1, WiFi drop). The checklist's own MEM-05 uses `MALLOC_CAP_8BIT`; use `MALLOC_CAP_INTERNAL` for what the stack uses and report PSRAM separately. *Check:* for every `heap_caps_get_*` and `ESP.getFreeHeap()` call, name the capability mask and the allocator that the consumer really uses; flag `MALLOC_CAP_8BIT` and `ESP.getFreeHeap()` on PSRAM boards.
  - **Wrong quantity:** total free instead of largest block, one block where two are needed, one block where the consumer needs block + two records + dictionary (AU-18: passed at 83,816 free / 32,756 block, second buffer failed -32512; fix: `twoRecBufProbe` allocates two blocks plus the job block at once). A gate floor of 0 on other board classes means no gate at all (FWNET_MIN_FREE 0, AU-21: passed at 86 KB, esp-sha 128 B bounce buffer failed, mbedTLS -9984 was reported as "No connection to GitHub"). *Check:* for every gate, write the consumer's allocation sequence and confirm the probe makes the same allocations simultaneously; check the constant per board class in the build matrix and flag any 0 or `#ifdef`'d-out floor.
  - **Wrong moment:** reading the gate right after BLE stop gives up to 10 KB low until the idle task frees deleted stacks, and TIME_WAIT sockets hold 3.6 KB for 2 minutes (see A2-21); the job pauses BLE before the gate so a live reading is false-negative (AUUX-4: 57 KB with BLE against 80-85 KB paused). *Check:* the gate reads under the same BLE/web state as the job will run in, after a short settle and a retry.
  - **Probe changes the measured state:** the probe itself allocates, so it must save and restore allocation-failure counters and be freed before the job (AU-18-rev). *Check:* the probe leaves heap and counters as found.
  - **Gate verified on one board only:** a gate that passes at idle with a phone connected still fails when the phone and a web tab are present (F7/F8). *Check:* run the gate with the worst combination of services, per board class.
  - **Features without a gate:** only the AU job is gated, plus the T-Deck heap-floor trim; web page rendering, config upload/download, ext-UDP JSON and NBR commands rely on the NULL result alone (CEN-27). *Check:* list the large transient allocations per feature and decide, per feature, between refuse, degrade and a 503.
- Grep:
  - `grep -nE 'getFreeHeap|getMinFreeHeap|getMaxAllocHeap|heap_caps_get|xPortGetFreeHeapSize|esp_get_free' src` -> 95 hits (each needs a mask check).
  - `grep -nE 'MALLOC_CAP_8BIT' src` (flag every hit on PSRAM boards).
- Flags/tools: native test for the gate function with fixtures for fragmented and unfragmented heaps (`test_fw_update`); alloc-fail counters (`heap_caps_get_alloc_failed_hook`).

### A2-10 Static RAM, IRAM and DRAM growth is invisible in the build summary
- Home: NEW SECTION "2.7 Static RAM, IRAM and Link-Region Budget" (place after §2.6)
- Status: new
- Rows: 22 | Yield: high
- Evidence:
  - OTA-LOWHEAP-01b (L94): S3 static RAM +20.8 KB (116,244 to 137,052) over 10 weeks, baseline never refreshed.
  - MEM-03 resource_watch (L48): guard watched `dram0_0_seg` only, `iram0_0_seg` at 99.98 % passed.
  - OTA-LOWHEAP-01c (L95): on S3 every IRAM byte beyond 16 KB removes one DRAM heap byte.
  - MEM-04 (L43): four envs within 4 kB of link failure (20 B IRAM, 1160 B DRAM).
  - MEM-01 (L139) / up#1115 (L200): `MAX_RING` 30 left 0.5 kB in `dram0_0_seg`, next static buffer failed to link.
  - 06b3a6db (L316): CI RAM check saw the summary line, +20-25 KB hidden.
- Draft:
  - **The summary line hides the regions that fail:** PlatformIO's `RAM:` line is PSRAM-inclusive and aggregate; ttgo_tbeam at 99.98 % of `iram0_0_seg` reported "RAM 8.7 %" and passed. One new libc call (`strtok_r` 124 B, `strptime` 2,265 B) can overflow IRAM. On ESP32-S3, IRAM beyond the first 16 KB shadows DRAM one for one, so an `IRAM_ATTR` or a pulled-in `xTaskGetHandle` is real heap loss (+372 B since 09-11). *Check:* read `iram0_0_seg`, `dram0_0_seg` and the flash segment from `firmware.map` per environment (`resource_watch.py regions`), never the summary; require a CI gate per env per region against a committed baseline (+1 KB tolerance), failing when the baseline or the map is missing.
  - **Growth over weeks is a drift, not a regression:** S3 static RAM grew 20.8 KB, 71 % from upstream (`nbrMatrix` 14,248, `msgstore` 10,200, byte rings 9,216, RM runtime 5,950) and the September 38 KB reclaim was spent again; the heap monitor cannot see heap lost at link time. *Check:* the baseline file has a refresh date and an owner; the gate runs in CI (it was only self-tested), covers every env (an earlier header regex saw 5 of 33 envs) and every PR states the static RAM delta per RAM class.
  - **Environments at the edge:** several envs sit within 20 B to 1.2 kB of link failure on a clean tree (T-Beam family 20 B IRAM, E22_XML 920 B to 1,160 B DRAM; RAK4631 flash 96.3 %). Every static allocation is then a build breaker, including upstream syncs (E22-DRAM-OVERFLOW: 40 B over on upstream, 648 B after a campaign). *Check:* list envs with less than 4 kB headroom per region; a PR that adds a static array on such an env needs a figure for that env in the commit message; confirm no env is excluded as "known broken" (it was never compiled).
  - **Flash headroom is the same class:** non-compressed page left 7,485 B in the Safeboot partition (87e3bcd9); a shell pipeline hid gzip failures behind the last `sed`. *Check:* partition headroom per image in the gate.
- Grep:
  - `grep -nE 'IRAM_ATTR' src` (S3 cost); `grep -nE 'strtok_r|strptime|sscanf|printf' src` for libc pulls into IRAM.
  - `tools/resource_watch.py regions` reads `iram0_0_seg`/`dram0_0_seg`; or `grep -E '^(iram0_0_seg|dram0_0_seg)' <build>/firmware.map`-style linker region lines.
- Flags/tools: `-Wl,-Map`, `xtensa-esp32-elf-size -A`, `idf.py size-components`, CI gate with a committed baseline.

### A2-11 Link-time pulls and non-const data move bytes into RAM or IRAM silently
- Home: NEW SECTION "2.7 Static RAM, IRAM and Link-Region Budget" (place after §2.6)
- Status: new
- Rows: 23 | Yield: medium
- Evidence:
  - D5-01 (L218) / W2 ota_html (L143): `ota_html[]` not `const`, 24,320 B in `.data` on both safeboot envs.
  - RAM-WSP-CAUSE (L356) / 938f0031 (L317): table of captureless lambdas not constexpr on nRF52 (`-std=gnu++11`), 880-1,000 B in RAM on every board.
  - W1-d1 (L147) / R3-01 (L210): `adc_chars[sizeof(struct)]` declares 36 copies, 1,296 B.
  - R3-04 (L211): tinyxml2 tarball ships `html5-printer.cpp` with `main()`, crt0 pulls iostream/locale (5,768 B DRAM, ~40 kB flash).
  - R3-02 (L295): board JSON `-mfix-esp32-psram-cache-issue` links 4,427 B of PSRAM code into IRAM.
  - R4-01 (L148): `LV_MEM_CUSTOM 0` pins a 48 kB LVGL arena in DRAM; one of five `lv_conf.h` copies.
- Draft:
  - **Initialised or non-const data:** a table without `const`, a constant that fails `constexpr` on one toolchain, or a table of `String` objects ends up in `.data` or the heap (RAM plus an image in flash), and zero-initialised unions are the way to put staging buffers in `.bss` (`six settings copies` 6 to 3 saved 6 kB RAM). *Check:* `nm --size-sort -S` on each image; list `.data` symbols above 256 B and justify each; require `const`/`constexpr` for tables, with a lint that refuses non-constexpr table producers; check each nRF52/ESP32 toolchain standard separately (`-std=gnu++11` rejects lambda-to-function-pointer constants).
  - **Array declared with the wrong size expression:** `T x[sizeof(T)]` makes `sizeof(T)` copies (36 copies of a 36 B struct, 1,296 B; flagged by a "do not re-correct" comment because the next reviewer will). *Check:* grep `\[sizeof\(` in declarations.
  - **Link-time pull-ins:** a library tarball with an example containing `main()`, a libc call, or a board flag pulls code and data into the segment that has the least room (iostream/locale 5.8 kB DRAM; psram init 4.4 kB IRAM; `-mfix-esp32-psram-cache-issue` removing it, IRAM free 20 to 4,972 B; `INADDR_NONE` constant 17 copies and 17 init_array entries on nRF52). *Check:* diff the map file symbol set when adding a library, a flag or a libc call; use `srcFilter` to build only needed sources.
  - **Config copies that drifted:** one of five `lv_conf.h` lacked `LV_MEM_CUSTOM 1`, pinning 48 kB (RAM 181,008 to 131,840 B after fix). *Check:* diff duplicated configuration headers key by key; keep one source.
  - **Defaults that cost RAM when the feature is off:** `MC_CAPTURE` defaulting on (1,388 B `.bss`), KISS costing 1.1 kB DRAM when disabled. *Check:* each feature macro's off state is measured (`.bss` delta) on the tightest env.
- Grep:
  - `grep -nE '\[sizeof\(' src` (declaration with `sizeof` in a size); `grep -nE '^(static )?(unsigned )?(char|uint8_t) [a-z_]+\[\] *=' src` without `const`.
  - `grep -nE 'LV_MEM_CUSTOM' -r config variants`.
- Flags/tools: `nm --size-sort -S -t d firmware.elf | head`, `-fdata-sections -Wl,--gc-sections`, `-Wl,--cref`, `-Wl,--print-memory-usage`.

### A2-12 Statically reserved buffers sized for the worst case or held while the feature is off
- Home: §17.3 Static vs. Dynamic Allocation Audit
- Status: extends (§17.3 prefers static allocation; the project's finding is that a static buffer for an optional feature costs heap on every node, and static versus lazy is a per-feature decision with a matching free)
- Rows: 31 | Yield: high
- Evidence:
  - HOLD-NONET-01 / 3c341d78 (L172, L42, L175): 6,144 B outage hold ring on every node, T114/T-Echo included, only gateways use it.
  - R1-04 (L144): `ringbufferRAWLoraRX` 109,040 B static on every node for one web page.
  - AppLink 5646e7e3 (L179): 5.4 kB static while off, T-Beam idle heap 3,360 B under baseline gate.
  - RAM-RECLAIM-01 (L106): four rings of 20 slots x 260 B, mean frame 77 B, replaced by byte rings -11.9 KB.
  - AU-17e (L83) / heap-4 (L197): lazy `calloc` on first rxlog view never freed.
  - neo-125 (L293): smaller ring on some classes dropped part of the config burst.
- Draft:
  - **Always-on static for an optional feature:** a buffer sized for the biggest board class lives in `.bss` on every node whether or not the feature is enabled (outage hold store 6,144 B on every node though only gateways fill it; RAW LoRa RX ring 109,040 B for one web page; AppLink 5.4 kB while off; msgstore mailbox 13.5 KB although the default mode is OFF; phone rings 5 KB without BLE). Fixes: allocate on first use tied to the enabling switch with a matching free (`udpHoldEnsure()` retry every 60 s, failure logged once; `rawLogEnsure()`; rings only while BLE runs inside the BLE life mutex). *Check:* list every static array above 1 KB, name the feature switch that gates it and its default; flag arrays that exist when the switch is off. For lazy allocation require: publish the pointer after zeroing, a NULL path that degrades with a visible message ("RX log buffer not available"), a matching free when the switch goes off, and a retry with back-off. Record the project rule: no new permanent allocation or static array on the classic class without a figure measured on the tightest board.
  - **Oversized relative to the writer's clamp:** rings and queue entries sized above the actual writer maximum (slot 246-260 B for a mean frame of 77 B and max of 111 B over 639 frames; `externQueueEntry buffer[500]` against a real maximum of 255 stored as 264). *Check:* compute `sizeof` against the writer clamp and the measured distribution, and size from the clamp (R1-01/03, R1-06). Do not shrink without a write-time bound (neo-125: a smaller ring dropped parts of the SN/IS config burst; a "one slot does not shrink" argument also held in the callsign-packing rejection).
  - **Size ladders and tier macros:** board-class macros (`UDP_HOLD_BYTES`, S3/RAK size tier costing 29,736 B more than classic) can silently place a 256 KB nRF52 board in the reduced-RAM ESP32 branch (BUF-LADDER: heltec_t114, t_echo get larger rings than RAK4631). An upstream override dropped by a sync merge reserved a 6,144 B ring on boards without network (624569ef). *Check:* print the effective size of every ring per env (effective-ini golden) and add `static_assert` that tie producers and consumers to one macro.
  - **Measure before claiming the saving:** the U8G2 frame buffer audit claimed 4,304 B, but two displays share one function-local static 1,024 B buffer; real saving about 1 kB (R4-02/03). *Check:* confirm each claimed reclaim with a map diff.
- Grep:
  - `grep -nE '^(static )?[A-Za-z_0-9 ]+ [a-zA-Z_]+\[[A-Z_0-9+* ]+\]' src` for large file-scope arrays; `grep -rnE 'ENSURE|Ensure\(' src` for lazy allocation sites.
- Flags/tools: map file diff per env; effective-ini golden for macro values.

### A2-13 Allocation result not checked, or failure not reported
- Home: §2.5 Null Pointer Dereference
- Status: extends (§2.5 lists unchecked `malloc/calloc/new`; add the display-buffer fallback class, library paths after failed allocation, silent skips and the dead check)
- Rows: 16 | Yield: high
- Evidence:
  - G08 (L12) / CEN-6 (L116): `ps_malloc` fails, `malloc` fallback unchecked, NULL reaches `lv_disp_draw_buf_init`.
  - PTR-01/02/03 (L168): `ps_calloc`, `ps_malloc` and `new` results used without NULL check.
  - lwip#4 (L153): `mem_malloc` result for lease and list node used unchecked, crashes `tcpip_thread`.
  - NIMBLE-F1-01 (L37): failed copy made `memcpy(item, NULL, n)` fault in the NimBLE host task.
  - CEN-24 / census-silent xTaskCreate (L289): 12 non-vendor `xTaskCreate` sites, 5 hazardous, `vTaskSuspend(NULL)` suspends the calling task.
  - topo_ui malloc (L290): `if (buf == NULL) return;` with no log, SD topology save skipped for good.
  - mbedtls-known (L304): known CVEs continue the handshake after allocation failure.
- Draft:
  - **Fallback allocation unchecked:** the PSRAM allocation is checked and prints "FATAL", then the `malloc` fallback is used without a NULL check and passed to the display driver (6 sites in T-Deck-Pro and T5; `tdeck_main.cpp` logs "FAIL" and falls through with a NULL buffer). *Check:* every allocation result, including the second attempt, is tested before the first use; failure either restarts with a log line or takes a defined degraded path. A message that says FATAL and carries on is a defect.
  - **Failing branch of a library:** after a failed allocation the next statement still uses the result (lwIP DHCP lease, NimBLE `memcpy(item, NULL, n)`, `m_attr_value[0]` write after failed constructor). *Check:* for each library call that can fail on low heap, trace one statement past the allocation; check the failure path in the patches we own (NB-01 itself lacked the guard).
  - **Silent skip:** `if (buf == NULL) return;` without a log or a counter, on paths that repeat (a periodic save skipped forever; a log line dropped when over 600 B; lost phone writes uncounted). Its sibling code logged `[NBR] not enough memory`. *Check:* every allocation failure increments a named counter and logs once, with free heap and largest block (`[AU];refuse;nomem`, the sprite acquire does it).
  - **Create calls whose handle is used next:** `xTaskCreate` results ignored followed by `vTaskSuspend(handle)` suspend the caller on NULL (T-Deck-Pro and T5 ports: 5 of 12 non-vendor sites hazardous), `xQueueCreate` checked at all 4 sites. *Check:* every `xTaskCreate`, `xQueueCreate`, `xSemaphoreCreate*` result checked.
  - **Fail-open after allocation failure in a security path:** known mbedTLS CVEs (CVE-2025-27810, CVE-2026-50581) continue the handshake after an allocation or SHA failure; mid-handshake allocation failure is realistic on a 100-150 KB heap. *Check:* pin the library version and apply the fix or cap the allocator.
- Grep:
  - `grep -nE '\b(malloc|calloc)\(' src` followed by `grep -A2` for `if \(!|== *NULL|== *nullptr`; 91 malloc-family sites, 22 judged, 3 hazardous (census-silent).
  - `grep -nE 'ps_malloc\(|ps_calloc\(' src`; `grep -nE 'xTaskCreate|xQueueCreate' src`.
- Flags/tools: `-Wnull-dereference`, `-fanalyzer`, cppcheck `nullPointerRedundantCheck`, allocator fault injection (fail the Nth allocation) on native envs.

### A2-14 Buffer in the wrong capability class: PSRAM versus internal and DMA RAM
- Home: Appendix B.8 PSRAM Safety
- Status: extends (B.8 covers DMA, stacks and ISR; add allocator placement of small allocations and driver bounce buffers)
- Rows: 7 | Yield: medium
- Evidence:
  - CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL 4096 (L222): every malloc under 4 KB lands in internal RAM even with 8 MB PSRAM.
  - persisted_msgs in ram-opti (L108): PSRAM allocator moves the vector, not the Strings it holds.
  - lvgl-draw-buffer (L375) / L360: SPI DMA source in PSRAM gets a bounce copy per flush; buffer smaller than one row hangs.
  - PSRAM-ISR (L274): PSRAM access from ISR crashes; heap-ring design constraint.
  - up#694 (L324): PSRAM flags missing from the board definition.
  - GPSV4-02 (L329): no runtime guard to tell 2 MB from 8 MB PSRAM.
- Draft:
  - **Placement is per allocation, not per container:** pointing the container's allocator at PSRAM does not move what it owns (a vector of structs holding `String` still allocates the strings in internal RAM, TD-20), and the SPIRAM malloc threshold sends every allocation below 4 KB to internal RAM. PSRAM telemetry then looks healthy while the internal heap drains. *Check:* for each large structure name where each of its sub-allocations lands; read `CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL` and log internal and PSRAM free separately.
  - **DMA and ISR sources:** SPI DMA from a PSRAM pointer silently gets a bounce buffer and a `memcpy` per flush; a draw buffer smaller than one row hangs the refresh; PSRAM access from an ISR or with the cache disabled crashes. *Check:* draw and DMA buffers use `MALLOC_CAP_DMA|MALLOC_CAP_INTERNAL`, sized at least one row; no PSRAM pointer is touched in an ISR or flash-write window; heap rings used from `OnRxDone` stay internal.
  - **Board definition drift:** PSRAM flags absent in `boards/*.json` or present but costing IRAM (A2-11); no runtime check separates 2 MB from 8 MB parts. *Check:* every PSRAM board has the flag pair, and an unflagged build is checked for PSRAM use at runtime (`psramFound()`).
- Grep:
  - `grep -nE 'ps_malloc|ps_calloc|MALLOC_CAP_SPIRAM|MALLOC_CAP_DMA|BOARD_HAS_PSRAM' src boards variants`.
- Flags/tools: `heap_caps_print_heap_info`, `CONFIG_SPIRAM_*` review.

### A2-15 Capacity or length updated before the allocation result is known; pointer and length from two reads
- Home: §2.2 Dynamic Memory Allocation Without Free
- Status: new
- Rows: 9 | Yield: medium
- Evidence:
  - NB-02 (L310, L311, L368): `m_capacity` raised before `realloc` succeeded, later append wrote past the block.
  - nimble#5 (L305): `append()` returns without copying, then `memcmp(m_attr_value, value, len)` reads 21-byte block for `len` bytes.
  - NB-F1 (L158) / NIMBLE-F1-01 (L37): data from heap copy, length from live value, copy fails.
  - nimble#6 NB-01 (L156): own patch wrote `m_attr_value[0]` after failed constructor `calloc`.
  - cbmc nimble_attvalue (L302): property `size <= capacity <= max, data[size]==0` under malloc failure, mutations revert NB-01/NB-02.
- Draft:
  - **State updated before the allocator answers:** `m_capacity = n; p = realloc(p, n)` leaves a fake capacity when `realloc` returns NULL, and later writes go past the block; the safe form is `tmp = realloc(p, n); if (tmp) { p = tmp; cap = n; }` (the classic `p = realloc(p, n)` loses the block on failure). *Check:* in every container wrapper and every patched library, order the statements: result tested, then pointer and capacity assigned together; the invariant `size <= capacity` holds on the failure path; assert it under allocation-failure injection (CBMC harness `nimble_attvalue`, mutants that revert the fix must fail).
  - **Pointer and length from different reads:** `getValue()` returns a copy while `getLength()` reads the live value; if the copy's malloc fails the copy has a NULL pointer and length 0 while the live length is n, and `memcpy(item, NULL, n)` faults in the host task. *Check:* take pointer and length from one object at one instant (`bleItemFromWrite()` seam); check a getter that returns a copy for a failure sentinel.
  - **Our patch needs the same review as the library:** NB-01 (null guard) was itself missing a null check for the failed-constructor case. *Check:* review each local patch hunk with the failed-allocation inputs.
- Grep:
  - `grep -nE '= *realloc\(' src lib` and in vendored libraries: `grep -rnE '\b([a-z_]+) *= *realloc\(\1' <path>` (assignment to itself loses the block); `grep -nE '\bm_capacity|capacity *=' ` near `realloc`.
- Flags/tools: CBMC harness with allocation failure, `-fanalyzer` (`-Wanalyzer-malloc-leak`), allocation-failure injection.

### A2-16 JSON document allocation per message and overflow not detected
- Home: §17.3 Static vs. Dynamic Allocation Audit
- Status: new
- Rows: 3 | Yield: medium
- Evidence:
  - CEN-17 (L127): `JsonDocument` per ext-UDP datagram, per outgoing message, per phone row, about 15 per command, 37 sites.
  - CEN-18 (L128): 0 uses of `overflowed()`/`memoryUsage()`; failed pool allocation sends a short or empty object.
  - R3-15 (L340): about 600-1000 B transient heap per EXTUDP frame, unquantified.
- Draft:
  - **Heap-backed JSON in the per-message path:** ArduinoJson v7 `JsonDocument` allocates its pool on the heap; one per received datagram and per outgoing message makes variable-size allocations in the recurring path (A2-05). *Check:* count `JsonDocument|DynamicJsonDocument` sites on the RX/TX path; prefer a fixed-capacity document or `snprintf` for fixed shapes; trace allocation per frame.
  - **Overflow is silent:** when the pool allocation fails, assignments become no-ops and `serializeJson` emits a short or empty object that is then sent (`extern_msg_json.h` returns the length unchecked). *Check:* after building a document test `doc.overflowed()` (v7) or `doc.memoryUsage()` against capacity; do not send on overflow, count it and log it; also check `deserializeJson` error and `DeserializationError::NoMemory`.
- Grep:
  - `grep -nE 'JsonDocument|DynamicJsonDocument' src` -> 37 hits; `grep -nE 'overflowed|memoryUsage' src` -> 0 real hits.
- Flags/tools: ArduinoJson `JsonDocument::overflowed()`, allocation-failure injection.

### A2-17 The measurement perturbs the result
- Home: NEW SECTION "2.6 Heap Budget: Contiguous Blocks, Admission Gates and Measurement" (place after §2.5)
- Status: new
- Rows: 15 | Yield: high
- Evidence:
  - OTA-LOWHEAP-01i (L101): INSTRUMENT image costs about 7 KB static RAM; all T-Beam `nomem` results of 11-23/24 came from INSTRUMENT images.
  - 4b610853 (L315): "nomem after download" was an artefact of the INSTRUMENT image; production staged fine.
  - FH-W0h (L64): claimed 66-72 KB heap regression was INSTRUMENT builds (about 3.5 KB) plus matrix conditions.
  - AU-13-bench (L53): warm node passed with internal min 3216 B; right after reboot the check failed with 5 allocation failures.
  - TBEAM-IDLEHEAP-01 (L39) / TBEAM-HEAP-01 (L260): 7 to 10.7 KB "regression" was 20 web requests right after boot.
  - reclaim_eval (L105): restart detection from 5-minute STAT lines missed a 4th reboot.
  - heaptrace.py tests (L369): shadow table wrong when another core's alloc of X arrives before the realloc free.
- Draft:
  - **Instrument image is not the product image:** heapwatch tables (22 KB, 13 KB DRAM overflow on T-Beam) and INSTRUMENT builds (7 KB static, 3.5 KB heap) change free heap and fragmentation, and flipped a "32 KB block present" result to "none". *Check:* every heap figure states image type; use plain INSTRUMENT for trend and the production image for any gate, release or "nomem" claim; record both.
  - **Wrong warm-up state:** a warm node passes where the node right after reboot fails (the AU-13 bench: internal min 3216 B with 5 allocation failures only after reboot), and a node after 20 web requests reads 7 to 10.7 KB lower. The measurement protocol is reboot, wait for the same settle time, run the same traffic, repeat (10x reboot+check; 20/20 after fix). *Check:* state reboot count, uptime, web, BLE and log state next to each heap number; compare against the previous commit built and measured the same way before calling it a regression.
  - **Two methods for events:** counting restarts from 5-minute STAT lines missed a reboot; the reliable method is the `millis()` back-jump over all timestamps. Comparing stack high-water marks across different uptimes is not a regression test. *Check:* count resets by two independent methods; compare equal uptimes.
  - **The instrument is itself code:** the allocation shadow table mis-attributes when another core's alloc arrives before the free line, when a free line is dropped or a realloc moves to PSRAM; parsers must accept both log field styles. *Check:* the heap-analysis tool has fixtures that go red (a verdict from an instrument that was never red is void).
- Grep:
  - `grep -nE 'INSTRUMENT_ENABLED|HW_OWNER_ONLY|HW_LIVE_N' src platformio.ini`.
- Flags/tools: `tools/bench/heap_idle.py` (release images only; `--boot-timeout-s 400` because over the console the heap shows only in the 300 s STAT line), `tools/bench/heaptrace.py`, `tools/bench/heaptimeline.py`.

### A2-18 Missing or insufficient heap monitoring and idle-heap baseline
- Home: Appendix B.2 RAM Fragmentation Prevention (RULE MEM-05)
- Status: extends (MEM-05 logs three figures with `MALLOC_CAP_8BIT`; add internal versus 8BIT, per-service marks, an idle-heap gate per RAM class, and counted drops)
- Rows: 13 | Yield: high
- Evidence:
  - CEN-26 (L136): STAT line carries only `heap=`, no minimum or largest block (T4 open).
  - heap-3 (L196): static resource baseline cannot see dynamic regressions.
  - AU-17b (L80): idle heap fell 74.6-85.4 KB to 66-72 KB in a day with no large static array in the diff.
  - heap_baseline.json (L109): one idle-heap entry, not in stage 3 suite.
  - HEAP-GATE-WAIVED (L358) / HEAP-GATE-SKIP-1030 (L350): gate skipped or waived in 6 releases.
  - up#816 (L330): `sbrk()` free-heap computation underflowed `uint32_t` in task context.
  - CEN-5 (L115): nRF52 largest-block probe mallocs up to the whole free heap each tick.
- Draft:
  - **Log the three figures, per capability class:** free, minimum free and largest block for internal RAM (and PSRAM separately), with `[HEAP]` marks per service at boot (free/min/maxalloc), a 60 s tick and the STAT line. A STAT that carries only total free hid the fragmentation in the T-Deck RCA. *Check:* the periodic status line prints all three; the alarm threshold is per board class (not a fixed 20 KB); minimum free decreasing monotonically means a leak (fit the slope, A2-27), largest block much smaller than free means fragmentation.
  - **Dynamic idle-heap gate per RAM class:** a static baseline (`resource_baseline.json`) cannot see service allocations at run time (a service held 8-13 KB with no change in the link map); the project has one idle-heap figure for the T-Beam only (64,016 B, tolerance 3,072 B) and it was waived or skipped in six releases because the node was unreachable. *Check:* an idle-heap figure per RAM class (classic no PSRAM, classic PSRAM, S3 no PSRAM, S3 PSRAM, nRF52) measured on a release image after boot, with the node kept reachable; a waived gate is recorded as an open risk, with the static delta reasoned.
  - **Monitor correctness:** computing free heap from `sbrk()` in task context underflowed (4294937228); use the RTOS heap API (`dbgHeapTotal()/dbgHeapUsed()`); a largest-block probe that mallocs up to the whole heap churns and can starve concurrent allocators. *Check:* the monitor does not allocate beyond a small cap and cannot underflow; use the allocator's own walk where one exists (`heap_caps_get_largest_free_block`).
  - **Live drain from help features:** AppLink 5.4 kB of idle heap gone (T-Beam 60,656 B vs 64,016 B baseline) was found by the idle-heap gate and fixed. *Check:* gate on release candidates and require static plus dynamic deltas in each PR.
- Grep:
  - `grep -nE 'getFreeHeap|getMinFreeHeap|getMaxAllocHeap|heap_caps_get|xPortGetFreeHeapSize|esp_get_free' src` -> 95; `grep -rn 'dbgHeapTotal\|sbrk' src/nrf52`.
- Flags/tools: `heap_caps_get_info`, `tools/bench/heap_idle.py`, `tools/heap_baseline.json`.

### A2-19 Heap operation under interrupt mask, in a critical section or in an ISR
- Home: §5.1 ISR Context Violations
- Status: new
- Rows: 3 | Yield: medium
- Evidence:
  - F2-1 (L361): nRF52 seven heap-allocating String copies inside `taskENTER_CRITICAL`, BASEPRI masked.
  - F2-2 (L362): ESP32 spinlock around String malloc can wait on the other core's heap spinlock, `INT_WDT` risk.
  - F2-1/F2-2 (L286): ESP32 lock removed (N-13); nRF52 POD snapshot proposed.
- Draft:
  - **String assignment (realloc) inside a critical section:** seven `String` copies inside `taskENTER_CRITICAL` mask SysTick and the SoftDevice on nRF52, and on ESP32 disable interrupts while the malloc can wait on the other core's heap spinlock (INT_WDT). The lock in the ESP32 case protected nothing, since producer and consumer ran in the same task. *Check:* grep each `taskENTER_CRITICAL`, `portENTER_CRITICAL`, `noInterrupts()` and ISR body for `String`, `new`, `malloc`, `std::vector`, `printf`; copy plain data (POD snapshot) inside the section and allocate outside it.
  - **Classic: no allocation in an ISR:** `malloc`, `new`, `String`, `printf` or any PSRAM access from an ISR is a crash or a deadlock against the heap lock. No MeshCom row; check as general knowledge. *Check:* the body of each `IRAM_ATTR` function and every function it calls has no allocation.
- Grep:
  - `grep -nE 'ENTER_CRITICAL|noInterrupts|portDISABLE_INTERRUPTS' src`, then read the section for allocation.
- Flags/tools: `-Wl,--wrap=malloc` abort-in-ISR hook (`xPortInIsrContext()`), `CONFIG_HEAP_TASK_TRACKING`.

### A2-20 Allocation order and lifetime mixing: long-lived small blocks and task stacks pin the layout
- Home: NEW SECTION "2.6 Heap Budget: Contiguous Blocks, Admission Gates and Measurement" (place after §2.5)
- Status: new
- Rows: 8 | Yield: medium
- Evidence:
  - OTA-LOWHEAP-01h (L100): 10 KB job task stack created before BLE pause landed in the biggest block, web Install staged 2 of 5.
  - AU-30 (L176): same with 616850e2; fix restart the job on a new stack while the largest block is held, 10/10.
  - CEN-4 (L114): long-lived lazy allocations after large transients pin the heap layout (rawLog, head accumulator).
  - CEN-2 (L112): per-response web TX block malloc'd and freed per page between longer-lived lwIP blocks.
  - heap-2 (L195): 12 KB task stack per job while high-water mark shows under 3 KB used.
  - F5 (L163): permanent object placed mid-heap shrinks the largest block between sessions.
- Draft:
  - **Task stacks and long-lived objects come out of the same heap:** a job task stack allocated before the BLE pause lands in the biggest block (25-30 KB left, 32 KB buffer misses), and a permanent object created mid-heap pins the layout (F5). TLSF size classes (n x 1024 - 12) mean the first large request splits the largest block once and later checks reuse the holes. *Check:* for each large job, order the allocations: large reservations first, then stack, then transients; allocate permanent small objects once at boot, before any large transient. Verify with a restart-on-fresh-stack test and 10 runs.
  - **Per-request transient between long-lived blocks:** a ~1.4 KB block allocated and freed per HTTP response is a fragmentation suspect while lwIP holds longer-lived neighbours (CEN-2, not changed by the campaign). *Check:* a static or reused buffer for per-request scratch, or at least one allocation per request with all frees ordered LIFO.
  - **Right-size stacks measured:** a task stack sized at 12 KB with under 3 KB used cost a 12 KB block at job start (heap-2: 8192, later 10240 when real TLS jobs left 5.7 KB of 12288). *Check:* use `uxTaskGetStackHighWaterMark` under the worst-case job, not the idle one.
- Grep:
  - `grep -nE 'xTaskCreate(PinnedToCore)?\(' src` for stack size arguments; `grep -nE 'FWNET_TASK_STACK|STACK_SIZE' src`.
- Flags/tools: `heap_caps_print_heap_info(MALLOC_CAP_INTERNAL)` before and after each step, `uxTaskGetStackHighWaterMark`.

### A2-21 Memory freed late: closed sockets, deleted task stacks and settle time
- Home: NEW SECTION "2.6 Heap Budget: Contiguous Blocks, Admission Gates and Measurement" (place after §2.5)
- Status: new
- Rows: 4 | Yield: medium
- Evidence:
  - AU-23 (L31): closed sockets hold 3.6 KB in TIME_WAIT for 2 minutes, RX log page keeps 5.2 KB.
  - d400b949 (L180): TIME_WAIT sockets and deleted task stacks not yet freed; fix clears TIME_WAIT, re-reads after the idle task frees stacks.
  - AU-23 campaign-release-gate (L70): gate read right after BLE stop up to 10 KB low.
  - AU-23-CAUSE (L357): closed web sockets held memory two minutes, job stack split the big block.
- Draft:
  - **Free is not immediate:** a closed TCP socket holds its PCB in TIME_WAIT for two minutes, a deleted FreeRTOS task's stack is freed only when the idle task runs, so a gate that reads right after a web page or after BLE stop reads 4-10 KB too low and refuses a job that would pass (AU-23: "Not enough free memory" after web use; fix: clear TIME_WAIT, retry the gate after 500 ms, restart once). *Check:* every gate or measurement that follows a teardown waits for settle (idle-task pass, TIME_WAIT purge) or re-reads, and a refusal is retried once before it is final; confirm with 20 consecutive passes (`au_gate_burst` 20/20, refusals 1/10 on the released build).
- Grep:
  - `grep -nE 'TIME_WAIT|tcp_abort|vTaskDelete' src`.
- Flags/tools: `vTaskDelay` after delete, lwIP `tcp_tw_reuse`/`TCP_MSL` tuning.

### A2-22 Large optional block held while unused, and the shed/re-acquire protocol
- Home: NEW SECTION "2.6 Heap Budget: Contiguous Blocks, Admission Gates and Measurement" (place after §2.5)
- Status: new
- Rows: 10 | Yield: medium
- Evidence:
  - AU-21 (L60, L91, L184): 160x80 sprite, 25,600 B internal heap every boot, also with display off, never freed.
  - AU-21-rev2 (L61): re-acquire every pass would calloc 25.6 KB and log per loop; mid-handshake re-acquire could starve TLS.
  - CEN-25 (L135): tracker release/re-acquire covered by host tests only, not on hardware.
  - AU-21b (L92): TLS heap failure reported as plain lowheap does not consume a download attempt, retried every 10 min forever.
  - FH-histclear (L282): every update check clears web message history because it reads the phone ring.
- Draft:
  - **Allocated at boot whatever the setting:** a display sprite of 25,600 B is allocated even when the stored display setting is off (Heltec Tracker had 26 KB less heap than V3), and the AU check then ran heap to zero (SHA bounce buffer failed, mbedTLS -9984). *Check:* every large allocation in `init*()` is conditional on the feature being enabled; list the 10 largest boot allocations per board.
  - **Shed and re-acquire protocol:** acquire is idempotent, release frees and a second release is silent, failure is logged with free heap and largest block; re-acquire is rate-limited (30 s) and never while a job is busy; the job sheds the block before CHECK/DOWNLOAD. A TLS failure from heap must have its own failure token that uses an attempt, or an S3 without BLE pause retries forever (AU-21b). *Check:* state machine of acquire/shed/re-acquire has tests for idempotence, rate limit and the busy state, and a hardware step (CEN-25: covered by host tests only).
  - **Shedding has side effects:** an update check cleared web message history because it reads the phone ring (FH-histclear, accepted). *Check:* list user-visible data lost per shedding action.
- Grep:
  - `grep -nE 'createSprite|tftSpriteReconcile|FW_SHED' src`.
- Flags/tools: host tests of the acquire/release pure logic (`test_tft_backlight`).

### A2-23 Failure blamed on heap that is something else, or heap blamed on the wrong layer
- Home: NEW SECTION "2.6 Heap Budget: Contiguous Blocks, Admission Gates and Measurement" (place after §2.5)
- Status: new
- Rows: 4 | Yield: low
- Evidence:
  - AU-28 (L103): patched HTTP header cap returned `-7` on a 4204-byte CSP line, read as "GitHub-side" and "lowheap".
  - AU-29 (L104): erase starved IDLE0 past the 5 s task watchdog, 4 of 11 installs reset.
  - AU #1187 (L364): TLS fail token blames heap when allocations failed; socket fd ignored in the error.
  - AU-W0 (L328): TLS check in the loop task gives TASK_WDT, in its own task min heap 5.4 KB.
- Draft:
  - **Attribute with an allocation counter, not a message:** a download failed since a library patch capped header lines; an erase held CPU0 for 260-900 ms per block; a TLS error code was mapped to "no connection" or "lowheap" from the code alone. *Check:* a failure is labelled "heap" only if the allocation-failure counter moved (`heap_caps_get_alloc_failed_hook`); otherwise rerun on a clean library store and the previous commit. Patch scripts that mutate a shared package store invalidate bisects (clean worktree per image, separate packages dir).
- Grep: omit
- Flags/tools: alloc-failure counters, clean-store builds.

### A2-24 A helper or probe feature that holds heap permanently
- Home: NEW SECTION "2.6 Heap Budget: Contiguous Blocks, Admission Gates and Measurement" (place after §2.5)
- Status: new
- Rows: 5 | Yield: medium
- Evidence:
  - WIFI-HEAP-01 (L28, L73, L88, L237): `esp_ping` session held a 3 KB task stack for good, idle heap -5,448 B, release gate red.
  - e34ca88b (L181): fix of the TD-21 fix; raw lwIP ICMP pcb in the tcpip thread, no task.
- Draft:
  - **Health probe costs more than it protects:** a WiFi liveness probe (written to recover from heap starvation) kept an `esp_ping` session and its 3 KB task for good and took the idle heap 5,448 B below the release baseline (63,884 B against 69,332 B). *Check:* every monitoring, probe or diagnostic feature has its idle heap and stack cost measured and gated; prefer a callback-driven design (raw pcb via `tcpip_try_callback`) to a task per feature.
- Grep:
  - `grep -nE 'esp_ping|xTaskCreate' src` for helper tasks.
- Flags/tools: idle-heap gate (A2-18).

### A2-25 Heap-pressure response: shedding policy and recovery
- Home: NEW SECTION "2.6 Heap Budget: Contiguous Blocks, Admission Gates and Measurement" (place after §2.5)
- Status: new
- Rows: 7 | Yield: medium
- Evidence:
  - TD-35 (L273, L335, L345): heap-floor trim deleted a tab it had emptied, the public tab vanished.
  - TD-37 (L35): 40 KB floor is the T-Deck's normal level with WiFi (25-41 KB), older messages keep being trimmed.
  - b6e5557e (L313): with WiFi the T-Deck runs below the floor so every new message trims.
  - TD-21 (L86): after heap starvation the IP path wedged while `WL_CONNECTED`, no recovery in 20 min (47 min in field).
  - bae97fd1/TD-22 (L182 counted in A2-01): 16-tab cap with LRU plus heap floor.
- Draft:
  - **Floor set at the normal operating level:** a "trim below 40 KB free" rule was the T-Deck's normal level with WiFi (25-41 KB), so trimming ran on every message; tabs the trim emptied were also deleted. *Check:* measure the idle distribution per board class before setting a floor; the floor sits below the p5 of normal operation with hysteresis; a trim policy drops data (messages), never structure (tabs, conversations), and has a test that it cannot remove the active tab or the last public tab (`test_heap_trim_never_removes_a_tab`).
  - **Starvation leaves a wedged-but-associated link:** after 5 failed 124 B DMA allocations (free 4.5 KB, largest block 1.5 KB) the IP path hung while `WL_CONNECTED`; a watchdog keyed on the link state alone never fired. *Check:* an application-level liveness probe (gateway ICMP) with escalation reconnect, reset, restart; the probe must not hold a task (A2-24) and must count only current-round replies.
- Grep:
  - `grep -nE 'WL_CONNECTED' src` for watchdogs keyed on association alone; trim floor constants in `msg_tab_policy.h`.
- Flags/tools: pure policy header with native tests.

### A2-26 `p = realloc(p, n)` loses the block, and `new[]`/`delete` or `malloc`/`delete` mismatches (classic)
- Home: §2.2 Dynamic Memory Allocation Without Free
- Status: new
- Rows: 0 | Yield: low
- Evidence: none in MeshCom history; general C/C++/embedded knowledge. Census: 3 `realloc` hits, 0 real sites; 5 `delete[]` all match `new[]` (CEN-9).
- Draft:
  - **Two allocator classics:** `p = realloc(p, n)` overwrites the only pointer with NULL on failure and leaks the block; `new[]` released with `delete`, or `malloc` released with `delete`, is undefined behaviour and corrupts the heap with some allocators. *Check:* grep `= *realloc\(` for self-assignment (use a temporary, A2-15); pair `new[]` with `delete[]` and `new` with `delete` (A2-04); do not mix `malloc` with `delete`.
- Grep:
  - `grep -nE '\b([a-z_]+) *= *realloc\(\1' src` (self-assigned realloc); `grep -nE 'delete [a-z_]+;' src` against `new .*\[` declarations.
- Flags/tools: cppcheck `mismatchAllocDealloc`, clang-tidy `cppcoreguidelines-owning-memory`, `-fsanitize=address`.

### A2-27 A slow leak shows only over days: trend, slope and control run
- Home: Appendix B.5 24/7 Stability Rules
- Status: extends (MEM-01 asks for a 48 h soak with minimum-free logging; add what the soak must conclude)
- Rows: 0 | Yield: medium
- Evidence: evidence is carried by rows counted elsewhere: AU-20 slope 1.00 to 0.00 over 100 forced cycles (L89), OTA-LOWHEAP-01e ratchet test 3 rounds flat (L97), HEAP-BASE-1106 "not a leak (flat within 112 B)" (L235), AU-17c per-check 0.1-0.3 KB unverified (L81), RX-01 "no leak below ~1 %/day" (notes-all, not a row), AU-13-bench 10x reboot+check (L53).
- Draft:
  - **Decide leak versus fragmentation versus noise by slope:** a leak of 50 B per cycle, a retained container and a one-time block split all look like "free heap fell". Fit free heap, minimum free and largest block against uptime and against the cycle count of the suspect operation: a falling minimum with falling largest block is a leak, a flat total with falling largest block is fragmentation, a one-step fall followed by a plateau is a split or a retained cache (V3 total flat 93-100 KB, largest block split once, later checks reuse holes, ratchet test flat). *Check:* the soak (24 to 48 h, plus a forced-cycle run of 100 cycles for pause/resume, connect and AU check) logs the three figures every 5 minutes; the verdict states the slope with its unit (B per cycle, kB per day), a control run that does not exercise the suspect operation, and a leak below the measurement noise (1 %/day) is stated as such. Count resets by two methods so a reboot does not reset the trend unnoticed (A2-17).
- Grep: omit
- Flags/tools: `tools/bench/heaptimeline.py`, `heap_idle.py`, ESP-IDF `heap_trace` standalone mode.

### A2-28 Plain `new` and library allocation on `-fno-exceptions` and mixed-exception builds
- Home: §2.5 Null Pointer Dereference
- Status: new
- Rows: 4 | Yield: medium
- Evidence:
  - CEN-7 (L117): about 12 `new` sites, 1 uses `std::nothrow`, dead `if (!x) return;` after plain `new`.
  - CEN-28 (L138): `-fno-exceptions` in some envs, `-fexceptions` in 47 ttgo_tbeam variants, no env catches `bad_alloc`.
  - IDF-5 (L164) / AE-02 (L169): `new char[len+1]` in `WiFiUdp`/`WiFiClient` aborts on failure; a LAN datagram or connect aborts the node at low heap.
- Draft:
  - **Plain `new` never returns NULL:** with `-fno-exceptions` a failing `new` aborts; with `-fexceptions` it throws `std::bad_alloc`, uncaught, which terminates. A `if (!p) return;` after plain `new` is dead code and gives a false sense of safety (LVGL event data, `new AuthArgs`, `new uint16_t[]` per scan step). Framework code has the same property (`WiFiUdp::parsePacket`, `WiFiClient`: one LAN datagram aborts the node at low heap; fixed in the local patch by malloc probe, `new(std::nothrow)`, closing the socket). *Check:* per environment, read the effective `-fexceptions/-fno-exceptions` flag; every `new` that can happen at low heap is `new (std::nothrow)` followed by a test, or replaced by a static pool; check framework patches for the same pattern.
- Grep:
  - `grep -nE '\bnew [A-Za-z_]+(\[|\(|;| \{)' src` -> 17; `grep -n nothrow src` -> 8 (1 real use, `mh_phone.cpp:293`); `grep -nE 'fno-exceptions|fexceptions' platformio.ini variants`.
- Flags/tools: `-fno-exceptions`, `-Wnull-dereference`, `-Wno-` none; compile each env with `-fno-exceptions` and fail on `throw`.

## Top patterns

1. **Total free heap is the wrong gate: the failing request needs one or two large contiguous blocks.** MeshCom's Auto Update on ESP32 without PSRAM refused with "Not enough free memory" after hours of uptime while total free was flat at 93-100 KB: TLS needs two simultaneous 16,717 B record buffers (about 66-69 KiB per download), the dry run needs a 32 KB inflate dictionary as one block, and a 10 KB job stack created before the BLE pause landed in the biggest block (OTA-LOWHEAP-01, AU-30, OTA-LOWHEAP-01g). *Check:* for every allocation of 8 KB or more, or any feature that needs two at once, write down block count, size and the measured largest block on an hours-old node per board class; hold the blocks across the whole job (reserved per-job buffer) instead of probing and freeing; state the peak budget per board class. → §2.6 (A2-08, A2-20)
2. **A heap gate that measures the wrong quantity never fires.** The AU gate counted `MALLOC_CAP_8BIT` (includes PSRAM) while mbedTLS allocates internal RAM, then tested one largest block where two were needed, then read 0 as floor on non-classic boards (AU-13, AU-18, AU-21, AU-D13). *Check:* for every `heap_caps_get_*` and gate constant name the capability mask, the consumer's allocation sequence and the floor per board class; make the probe allocate the same blocks simultaneously and restore the failure counters. → §2.6 (A2-09)
3. **Retained state that grows until reboot is the real heap leak.** The T-Deck kept a RAM-only copy of every message (`persisted_msgs`, cap 1000), uncapped tabs and a view list never trimmed; after about 250 messages 124 B DMA allocations failed and WiFi wedged (TD-20, TD-22, H1). *Check:* for every container, state cap, byte cost against the smallest idle heap and drain; flag any writer without reader; inject N messages and expect a plateau of free heap and largest block. → §2.2 (A2-01)
4. **Static RAM and IRAM growth eats heap and the build summary does not show it.** ESP32-S3 static RAM grew 20.8 KB in ten weeks unnoticed, the `RAM:` line is PSRAM-inclusive, a guard that read only `dram0_0_seg` passed an env at 99.98 % `iram0_0_seg`, and on S3 each IRAM byte beyond 16 KB costs a DRAM heap byte (OTA-LOWHEAP-01b/c, MEM-03). *Check:* read `iram0_0_seg` and `dram0_0_seg` from the map per env, gate against a committed baseline in CI with missing baseline failing, and require the static delta per RAM class in each PR. → §2.7 (A2-10, A2-11, A2-12)
5. **Measurement images and warm-up state change the answer.** All T-Beam `nomem` results of 11-23/24 came from INSTRUMENT images (about 7 KB less boot heap), a 10.7 KB "regression" was 20 web requests after boot, and a warm node passed where the node right after reboot failed with 5 allocation failures (OTA-LOWHEAP-01i, TBEAM-HEAP-01, AU-13-bench). *Check:* state image type, uptime and traffic with every heap figure, measure production images for any gate claim, compare against the previous commit measured identically, and repeat 10x reboot+check. → §2.6 (A2-17, A2-27)
6. **Hidden allocation in the log path starves small fixed pools.** `Print::printf` mallocs above 64 B, so a security fix that re-formatted `printf("%s", buf)` allocated on every log line and left the NimBLE mbuf pool (`MSYS1_BLOCK_COUNT=4`) empty: the node ignored `CONNECT_IND` and the central saw 0x3e, with no out-of-memory message (N-18, SEC-02). *Check:* every `printf`, String helper and `std::string` use on RX, relay and BLE paths; require stack `snprintf` plus `Serial.write`; count allocations per frame in a heap trace. → §2.1 (A2-06, A2-05)
7. **Per-cycle orphans leak a few bytes that only the largest-block curve shows.** `ble_hs_flow_init` and `_startup` both created the timer on one handle, leaking about 50 B and one block per BLE pause (largest block fell 14 KB over 100 cycles, AU-20), and the first RCA read an uncompiled `#if` branch. *Check:* a 100-cycle forced driver for every pause/resume, connect/disconnect and re-init, slope of free and largest block, a control run without the cycle, and the compiled branch resolved against `sdkconfig`. → §2.2 (A2-02, A2-27)
8. **Unchecked or dead-checked allocation.** `ps_malloc` failed, the `malloc` fallback was unchecked and a NULL draw buffer reached the display driver (G08, CEN-6); plain `new` on `-fno-exceptions` aborts so `if (!p) return;` is dead (CEN-7); a LAN datagram aborted the node through `new char[len+1]` in the framework (AE-02). *Check:* test every allocation result including fallbacks, read the exception flag per env, count and log each failure with free and largest block, and run allocation-failure injection on native envs. → §2.5 (A2-13, A2-28, A2-15)

## Proposed new sections

- **2.6 Heap Budget: Contiguous Blocks, Admission Gates and Measurement** (place after §2.5). Scope: how much heap a job needs, in which blocks, how to gate admission, and how to measure it without perturbing it. P-ids: A2-08, A2-09, A2-17, A2-20, A2-21, A2-22, A2-23, A2-24, A2-25. Intro: Total free heap does not predict whether a request for one or two large contiguous blocks succeeds. Audit every large allocation as a block count and size against the largest block measured on an hours-old node of each board class, and audit every gate for the quantity and capability class it reads.
- **2.7 Static RAM, IRAM and Link-Region Budget** (place after §2.6). Scope: bytes lost to the link, before the first malloc. P-ids: A2-10, A2-11 (A2-12 is homed in §17.3 and cross-referenced here). Intro: Static data, IRAM and linked-in library code reduce the heap permanently and do not show in the PlatformIO `RAM:` line or in a runtime heap monitor. Read each linker region from the map per environment and gate it in CI against a committed baseline.
- Outside new sections: A2-14 to Appendix B.8, A2-18 and A2-27 to Appendix B.2 and B.5 (replace the `MALLOC_CAP_8BIT` examples in MEM-05 with `MALLOC_CAP_INTERNAL` and state PSRAM separately; the rule text "never mix malloc with pvPortMalloc" has no MeshCom row and should be re-checked for ESP-IDF where `malloc` maps to `heap_caps_malloc`).

## Unassigned

- W3-STRING-PTR L50 (from: backlog-journal-2) and neo-97 L299 (from: changelog 2nd): a `String` member persisted as a raw struct writes a heap pointer; belongs to the config persistence topic (§16/§20), not heap.
- W6b L146 (from: changelog): RING_OVERFLOW diagnostic suppressed for the UDP ring; ring diagnostics, not heap.
- OTA-LOWHEAP-01/#1320/TD-35/TD-36 L191 (from: gitlog-2): mixed row (nRF52 sync word and two undescribed T-Deck defects); unverifiable as heap evidence.
- RM-NVS-01 L272 (from: backlog-2 2nd) and 1cfa8ca2/RM-NVS-01 L321 (from: gitlog-2 2nd): NVS fill hypothesis, flash persistence not heap.
- WEB-TX-01 L281 (from: campaigns-1 2nd): T-Beam web pages aborted, cause unconfirmed (60/60 loads clean); possibly related to the per-response TX block (A2-20) but not stated.
- R3-12 L297 (from: changelog 2nd): `mheardLat/Lon` double to float layout change; type topic.
- ETH-06 L346 (from: release 2nd): W5100S socket considered open after hardware reset, loop hang; network state machine.
- dedup ring L359 (id "-", from: rest-1 2nd): 60-slot dedup ring rotation, protocol topic.
- #1182 L366 (from: suites-4 2nd): TFT backlight; unrelated to heap.
- support-repo_file.h L367 (from: suites-4 2nd): test-infrastructure helper; unrelated to heap.
- Spot-check: AU-17b (L80) is marked "cause not stated"; TBEAM-IDLEHEAP-01 appears in L16 (closed, not a defect), L39 (closed, not reproduced) and L166 (open, cause not stated), with conflicting dispositions; AU-17 (L26) "closed unreproduced" against the same id in L56 and L79 (reproduced with measurements); AU-22/AU-24/AU-25 rows (L34, L347, L348) are open and later subsumed by OTA-LOWHEAP-01; CEN-5 (L115) harm is inferred; CEN-14 (L124) is inferred boot-time; L125 and L208 give different object counts for the same table (160 vs 150 + 20) and L142 says 17 for `strCountry`.
- `OTA-LOWHEAP-01` L151/L152 (formal-gaps) describe archived TLA+ models whose properties partly held by construction (notes-all: about a third); used only as evidence of the failure shape, not as proof.

## Coverage ledger

rows in topic file: 368; assigned: 356; unassigned: 12; patterns: 28 (new 17, extends 11, covered 0)
