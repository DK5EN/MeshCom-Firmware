# B1 concurrency patterns (wave 2 condenser draft)

Row file: /tmp/audit-research/w2/B1-concurrency.rows.md (291 primary, 131 secondary). Each row is assigned to exactly one pattern below; cross-references name the neighbour pattern where a row also fits elsewhere. Bus-collision aspects (SPI/I2C) are kept only as concurrency and cross-referenced to F1.

## Part 1: patterns

### B1-01 Atomic or volatile index mistaken for mutual exclusion (multi-step enqueue stays open)
- Home: §17.1 SPSC vs. MPMC Queue Safety
- Status: extends (§17.1 covers memory ordering and `used` flags, not the multi-writer slot fill; §3.1 only says "make atomic")
- Rows: 12 | Yield: high
- Evidence:
  - N-14 (catalogue): 16 callers wrote ringBuffer[iWrite][...] then called addTxRingEntry; atomic indices do not exclude.
  - F2-4: atomic iWrite/iRead (C1 fix) do not make slot fill plus enqueue atomic; relay and user frame spliced.
  - N-14 (backlog-journal-2): enqueue from loop and timer tasks not atomic; fixed under taskENTER_CRITICAL, 16 call sites.
  - N-14-SCOPE: eleven callers fill slots themselves; clean fix needs reserve-then-write at all sites.
  - C10: atomic indices mistaken for mutual exclusion of multi-step slot fill (code-quality-2.0).
  - F2-nrfeth: iWrite++ non-atomic read-modify-write on an atomic ring index, reachability unverified.
- Draft:
  - **Atomic index is not a critical section:** making `iWrite/iRead` atomic or volatile protects only the index word. A multi-step enqueue (choose slot, copy payload, set length/priority/status, advance index) with two writers interleaves mid-`memcpy` and puts a spliced frame on air or an orphaned slot in the ring. MeshCom's nRF52 TX ring had a second writer in the timer-service task (OnRxDone) and 16 caller sites that filled `ringBuffer[iWrite]` themselves before calling `addTxRingEntry` (N-14, F2-4, C10); the earlier atomic-index fix reached the audit as "done" and left the splice open. *Check:* for every ring with more than one producing context, list the producers and require ONE helper that does slot choice, payload copy, metadata and index advance inside one lock; grep for callers that write the slot array directly; flag `idx++` on an atomic (separate load and store) and indices loaded more than once per operation (F2-nrfeth, iWrite loaded thrice).
  - **Test the enqueue with a random multi-writer stress against the extracted core:** MeshCom's `test_txring` stress of distinct slots and the TLA+ `txring` model (NoSharedSlot, NoSplice) are the pattern; host unit suites cannot see preemption by themselves.
- Grep:
  ```
  ringBuffer\[(iWrite|[a-zA-Z]*Write)\]
  (iWrite|toPhoneWrite|udpWrite)\+\+
  ```
- Flags/tools: ThreadSanitizer on a host build of the extracted ring core; TLA+ or CBMC model with two producers.

### B1-02 Check-then-act split over two lock sections, or over a lock-free pre-check
- Home: NEW SECTION "3.7 Check-Then-Act, Stale Generation and Re-entrancy" (place after §3.5; see Part 3)
- Status: new (§3.1 and §17.1 name TOCTOU only for length-versus-payload)
- Rows: 16 | Yield: high
- Evidence:
  - F2-5 (formal, up#1337/#1346): peek and pop in two lock sections; writer in between gives a frame sent twice or lost.
  - BPF2: overflow eviction relocates the iRead entry; a concurrent drop can delete a CRITICAL DM.
  - BLE-N3: bf_peek then bf_tail_gen; eviction between paired frame A with frame B's generation.
  - N-24: indirect eviction orphaned an occupied slot, a never-sent message invisible.
  - up#792: restore decision used a status saved before TX; ACK during TX ignored, message re-sent 9 s after ACK.
  - up#1186: relay abort check read a TX slot without the ring lock before freeing it.
- Draft:
  - **Decision and action in different critical sections:** a reader that takes a lock to look (generation, status, length, count), releases it, and takes the lock again to pop/free/restore acts on a world that the other task has already changed. The fix is one operation per lock section, or an operation that carries what it observed and re-validates it inside the second section: `bf_peek_gen()` plus `bf_pop_if(gen)` (F2-5, BLE-N3, BLE-N1..N4), "re-validate len, priority and age inside the critical section" (BPF2), "re-read the ring under the ring lock before freeing the slot" (up#1186). Eviction that relocates an entry (BPF2, N-24) invalidates every idempotency argument of the form "both writers only write len=0". *Check:* for each pair `look()` then `act()` on shared state, find whether a lock section boundary lies between them; list every writer that can run in the gap (eviction, ACK scan, sweep, timer task) and require either one section or a generation/compare-and-act primitive. A plan that says "this writer is idempotent" must be checked against every other writer, not only the one named.
  - **Accepted residual windows must be written down with their consequence:** MeshCom accepted "one duplicate send or a dropped stale copy" (QRT-B-lock, DM-03); the audit records the window, the worst case and the reason, otherwise the next reader re-reports it.
- Grep:
  ```
  bf_peek|bf_pop|peek.*pop
  taskENTER_CRITICAL|portENTER_CRITICAL|NBR_LOCK|BF_LOCK|MSGSTORE_LOCK
  ```
- Flags/tools: TLA+ model with the reader's two steps as separate actions (bytefifo, txring); CBMC with a shadow model (specs/cbmc byte_fifo); regression test that fails on the pre-fix reader (`bytefifo_was_udp_dup/loss`, test_byte_fifo).

### B1-03 Reader copies or iterates a live ring without a snapshot under the lock
- Home: §17.1 SPSC vs. MPMC Queue Safety
- Status: extends (§17.1 has the CONC-18 length/payload TOCTOU; lacks iterators, detach/attach and lock-free scans)
- Rows: 9 | Yield: medium
- Evidence:
  - CONC-18 (catalogue): sendToPhone re-read length/status from the live ring after the check.
  - bf_iter_begin (CHANGELOG-snf): three unlocked reads, eviction in between rendered garbage on the web page (field).
  - #1157/f1c5b14f: iterator and AU job attach/detach must be under the ring lock.
  - BPF12: lock-free count scan during relocation counts an entry twice or not at all, error band +/-2.
  - BLE-RING-OVERFLOW: web message iterator snapshot taken without BF_LOCK.
- Draft:
  - **Iterator or consumer reads several fields of a live slot without one lock:** length is read, the payload is copied later, and a writer wrapped the ring in between (frame with old length and new body), or an iterator reads oldest/frames/evict_gen in separate steps and an eviction makes the page render garbage (CONC-18, bf_iter_begin, neo-127, BLE-RING-OVERFLOW). Read-only reporters (web, JSON, console) are full race participants. *Check:* every consumer that reads more than one word of a shared slot takes a snapshot of length plus payload (or the whole iterator state) inside the ring lock and works on the copy; lock-free statistics scans get an honest error bound in the comment (BPF12). Add a test that evicts between the iterator's steps.
- Flags/tools: byte_fifo regression cases for iterator-under-eviction; TSan on the host ring core.

### B1-04 Sibling rings, queues and tables that did not get the same concurrency fix
- Home: §3.1 Race Conditions on Shared Data (M4, "Sibling indices a partial fix missed")
- Status: covered (only new evidence)
- Rows: 11 | Yield: high
- Evidence:
  - CONC-16 (catalogue, backlog-journal-1): udp ring left unguarded; earlier claim "not linked on nRF52" was wrong.
  - T3-8 / f3-buffers: toPhone, udp and ComToPhone indices stay plain int while iWrite/iRead became atomic.
  - F2-5/CONC-15/CONC-16 (review-dir-1): ComToPhoneWrite/Read was not even in the audit list.
  - up#1102 3.8 and 3.9 (CONC-15/18, CONC-16): both rings reached from the timer-service task, no lock.
  - U2 (suites-4): ESP32 and nRF52 UDP drains lived in two files and drifted; carved and run in one binary over the same ring.
  - CONC-15/16 (code-audit-20260712): missed by the recent atomic-index fix.

### B1-05 Shared table, counter or struct touched by the radio task and the loop task without a common lock (asymmetric locking)
- Home: §3.1 Race Conditions on Shared Data (H3; add nRF52 radio-task tables)
- Status: extends (H3 and §15.2 cover pools; the MeshCom rows add dedup, limiter, mailbox, blocklist, neighbour, GPS table and diagnostic counters, plus the "benign, accepted" disposition)
- Rows: 23 | Yield: high
- Evidence:
  - dm-s21-F3 / F3 (rest-1): dedup and limiter tables shared between _lora_task and loop task, torn verdict.
  - up#1238 1.6 / MBOX-LOCK: mailbox table without critical section; late copy of an acknowledged message delivered twice (field).
  - BULK-A1-nrf: relayNoiseEstimate read without the critical section used by the push.
  - H-10 (REVIEW.md s3): locks cover every reader and writer, including free/reset path and read-only reporters.
  - GPS-SKY-lock: sky table fed by gps_task and drawn by loop; portMUX because the task is suspended from outside.
  - F2-15: stats and CSMA vars written by radio context and reset by loop (diagnostics themselves unreliable).
- Draft:
  - **One unlocked path defeats the locked ones, on the platform where the radio callback is its own task:** on nRF52 OnRxDone runs in the LORA task or the timer-service task, so every table it touches (dedup, re-ack limiter, store-and-forward mailbox, blocked-call list, relay noise estimate, neighbour matrix, GPS satellite table, lazily allocated raw-log ring) is shared with the loop task; ESP32 runs the same code in one task and shows no defect. MeshCom found each of these by review, several only after a field duplicate (up#1238 1.6). *Check:* build the table of shared objects by context (see B1-08 for the method): for each object list all writers and readers by task, then confirm one lock or one-writer rule. Include read-only reporters, `free`/reset paths, lazy init (publish the pointer after the zeroing allocation and read it once into a local, R1-04-PUBLISH) and wrap-around-prone counters read by the web page (a `-1` shown as 255, row 78). When a race is "accepted" (dedup F3, counters F2-15) record the worst case (one torn verdict, one wrong LED) and the owner.
  - **Where a mutex could hang, use a spinlock and say why:** GPS-SKY-lock uses a portMUX because `gps_task` is suspended from outside and a held mutex would never be released (also B1-37 for the classic task-deleted-while-holding case).
- Grep:
  ```
  extern\s+.*\b(ringBuffer|mheard|dedup|limiter|mailbox|msgstore)
  NBR_LOCK|BF_LOCK|MSGSTORE_LOCK
  ```

### B1-06 The same handler runs inline in a driver callback on one platform and in the loop task on the other
- Home: §3.1 Race Conditions on Shared Data (M3)
- Status: covered (only new evidence; add the consequence for sanitising and PIN checks)
- Rows: 10 | Yield: high
- Evidence:
  - CONC-14 (catalogue, nrf52_ble.cpp bleuart_rx_callback): readPhoneCommand ran in the Bluefruit task; fixed by bleQueue (a441ece6).
  - up#1102 3.6 and F2-11: commandAction, save_settings and shared rings in the BLE task concurrently with the loop.
  - R1-taskctx (REVIEW.md s1.1): validation must run on both entry points; nRF52 saved unsanitised from BLE.
  - BLE-N4: after CONC-14 the PIN check ran later in the loop, so a wrong-PIN phone stayed until the next write.
  - 83a251c0: console `--spectrum` ran an unguarded sweep that the web "Scan now" path guarded.
- Draft (extends M3):
  - **Moving a handler to the queue moves its side conditions too:** after deferring `readPhoneCommand` into the loop (CONC-14), checks that relied on callback context (disconnect on wrong PIN, BLE-N4) and entry-point validation (R1-taskctx) must be re-checked, and a second entry point to the same operation (console versus web, 83a251c0) must carry the same guard. *Check:* for each feature with two platform paths or two entry points, diff the task context, the validation and the busy/guard checks, not only the code.

### B1-07 Whole-struct settings copy from a callback task into the live configuration
- Home: §16.3 Settings Concurrency
- Status: covered (only new evidence; adds the staging-buffer re-copy lesson and the double-tear)
- Rows: 8 | Yield: high
- Evidence:
  - CONC-17 (up#1102 3.7): memcpy of whole meshcom_settings from the BLE task; new callsign with old suffix, then flashed.
  - F2-12 (concurrency-map): ~400-byte copy at prio 2 tears callsign and a double lat; plus delay(1000) inside the callback.
  - CONC-17b (CHANGELOG-neo): first fix converted the shared staging buffer outside the critical section; two images spliced.
  - F2-8/F2-20 neighbours: double fields tear on a 32-bit MCU (see B1-32 rows 103, 272).
- Draft (extends §16.3):
  - **The staging buffer is itself shared:** staging the BLE settings in a private buffer and applying once per loop fixes the live-struct tear, but converting or validating the staging buffer in place, outside the lock, lets the next callback splice two images (CONC-17b). *Check:* copy the staged image under the lock, convert and validate the copy, then apply under one critical section; treat `double` and 64-bit fields as multi-word values that tear on a 32-bit MCU.

### B1-08 A premise about execution context stated as universal but true on one platform only
- Home: §3.1 Race Conditions on Shared Data (new bullet) and §12.3 ESP32 Dual-Core Safety
- Status: extends (§3.1 states the platform-divergence principle; no checklist text on equal-priority tasks, the timer-service task, or "refuted because everything runs in the loop")
- Rows: 19 | Yield: high
- Evidence:
  - BPF1: getNextTxSlot assumed reader-only; it also runs via csma_compute_timeout from OnRxDone in the nRF52 timer task.
  - BP-D8: commit message claimed no concurrency; OnRxDone also calls addTxRingEntry from the timer task.
  - N-15: spin-wait guard removed because readPhoneCommand "runs in the main loop"; false on nRF52 (documentation-induced regression).
  - C-01 (catalogue): concept claimed OnRxDone runs in an ISR or high-priority LORA task; LORA task is prio 1, the real preemptor is the prio-2 timer-service task with a 1 KB stack running a 968-line OnRxDone.
  - N-16 (workflow-notes): nRF52 equal-priority tasks swap at any instruction; unprotected shared multi-step state.
  - F2-20 / NBR-LOCK: "single-context ESP32" conclusions void for T5-ePaper and T-Deck Pro, where unpinned tasks run checkRX.
  - RX-DEAF-01 (15d0627b): ESP32 poll set is_receiving copied from an nRF52 callback that ESP32 never registers; node deaf until reboot.
  - F13: 2-slot KISS queue producer and consumer are one task on ESP32, two tasks on T5-ePaper.
- Draft:
  - **Context claims are per platform and per board, and must name the task:** "runs in the loop", "ISR context", "single core", "higher priority" were each true on one target and false on another in MeshCom (BPF1, BP-D8, N-15, C-01, F2-19, F2-20). On nRF52 OnRxDone is reachable from the LORA task (prio 1, same as loop, time slicing makes them swap) and from the timer-service task (prio 2, 1 KB stack); on ESP32 it runs in the loop task, except on T5-ePaper and T-Deck Pro where unpinned prio 20-24 tasks call it. *Check:* before accepting any "no concurrency" or "idempotent" argument, build a table `function -> {task, priority, core}` for each board family (use `grep -rnE 'xTaskCreate|attachInterrupt|xTimerCreate' src` as the census, 19 hits in MeshCom) and verify against the build's real priority macros (C-01b: a library `#ifndef TASK_PRIO_NORMAL` cannot see an enum, so the macro 1 wins over the enum 2).
  - **A race refuted by context is a valid result, record it:** BMX-REFUTED, GWRX-01-nrf52 and tdeck_theme apply were closed because everything runs in the loop task (or because enqueue and scan are both under the critical section); say so with the evidence, and re-open when a task is added. A lone `#ifdef BOARD_X` guard that "should" be wider is checked with the compile database before widening (RF-07).
  - **Platform scheduler position decides a write order:** two writers of one flag (D1-10-RACE / neo-68b `bNTPDateTimeValid`, CET-race) have an undefined order on ESP32 and a fixed one on nRF52; do not migrate such a timer without recording the order.
- Grep:
  ```
  grep -rnE 'xTaskCreate|attachInterrupt|xTimerCreate' src
  ```
- Flags/tools: a generated context map (`docs/architecture/09-concurrency-map.md` in MeshCom) reviewed per release; bench pair of ESP32-S3 cannot observe nRF52-only races (F2-bench note in the pattern notes).

### B1-09 Comment or document claims an execution context or protection that was or became false
- Home: NEW SECTION "3.8 Execution-Context Map and Premises" (place after new §3.7)
- Status: new
- Rows: 9 | Yield: medium
- Evidence:
  - dm-11 T4: advisor claim "ACK path runs in a 1 kB timer-service task" false (16 kB _lora_task); stale comment remains.
  - GWRX-01: comment says getNextTxSlot runs under taskENTER_CRITICAL in doTX; the call is unlocked.
  - F2-11: comment "runs in Main Loop, no cross-core conflict" (true on ESP32 only) justified removing a guard.
  - F2-18: comment calls OnHeaderDetect an ISR; it runs in the LORA task.
  - DISPLAYMUX / neo-49: spinlock removed but three comments still claim pendingDisplayMsg is spinlock-protected.
  - F2-head: architecture diagram labels OnRxDone as IRQ context and mis-orders the pipeline.
- Draft:
  - **A context comment is a claim to test, not evidence:** comments and diagrams that say "ISR", "loop only", "protected by X" are wrong often enough that a wrong one removes a real guard (F2-11), keeps a dead lock variable alive (DISPLAYMUX, neo-49), or points test authors at correct code (F2-head). *Check:* for every comment containing `ISR`, `IRQ`, `main loop`, `under lock`, `critical section`, trace the callers and confirm; when a fix removes a lock, grep the old variable name in comments, externs and docs and delete them in the same commit.

### B1-10 A concurrency fix hardened a variable nobody reads (or closed an item without checking the call site)
- Home: NEW SECTION "3.9 Verifying the Concurrency Fix Itself" (place after new §3.8)
- Status: new
- Rows: 8 | Yield: medium
- Evidence:
  - F2-6 (review-dir-1): audit item "scanFlag -> atomic: done" applied to a variable with zero readers and zero writers.
  - F2-9: `g_task_event_type |=` from three contexts with zero readers in src; claimed lost-update refuted, the variable is dead.
  - F2-ble-busy: ble_busy_flag used as a lock, both callers loop-only on both MCUs; guard is a no-op, claimed race refuted.
  - F6-2 / Nr 32: finding closed as "already volatile, no change" against the rule that volatile alone is not thread-safe, without reviewer sign-off.
  - F2-18: LORA_ISR_DEBUG defined nowhere, five traces and the overwrite counter are dead.
  - bulk-F11: dead lazy init inside a RAK critical section.
- Draft:
  - **Hardening and "done" marks on code that nothing exercises:** before accepting a concurrency fix, grep the variable for at least one reader and one writer on different contexts (F2-6, F2-9); a lock around no concurrency or a flag used as a lock with single-context callers is a no-op that misleads later reviewers (F2-ble-busy). A fix table row marked "done" for `volatile` against a rule that says `volatile` is insufficient is not done (F6-2, B-3 transmissionState). Debug guards whose macro is defined nowhere (LORA_ISR_DEBUG) silently disable the detector. *Check:* for each hardened variable name the reader task, the writer task and the test that fails without the change; delete dead variables rather than hardening them.
- Grep:
  ```
  grep -rn 'LORA_ISR_DEBUG' src platformio.ini
  ```

### B1-11 Over-synchronisation: atomics, spinlocks and critical sections where one task owns the data
- Home: NEW SECTION "3.9 Verifying the Concurrency Fix Itself"
- Status: new
- Rows: 8 | Yield: medium
- Evidence:
  - N-13 (backlog-journal-1): 14 over-synchronised flags (scanFlag, displayMux, ch_util_*, is_receiving); 2 of 14 not real defects, 7 fixed.
  - F2-2: displayMux "RACE-01 fix" protects nothing on ESP32 (producer and consumer both loopTask) while interrupts are off around String malloc, INT_WDT risk.
  - up#1102 3.3-3.5: wrong assumption that OnRxDone is ISR context on ESP32; three sync points guarded state nothing touches concurrently.
  - N-13-ESP32 / RING-IDX: atomic ring indices on single-context ESP32 de-atomized, `ring_index_t` per platform.
  - F2-over: 14 objects atomic/volatile/locked yet single-context.
- Draft:
  - **Synchronisation without a second context costs and hides truth:** MeshCom wrapped single-task ESP32 state in atomics, a spinlock and critical sections after an ISR-context assumption that was false there (up#1102 3.3-3.5, N-13). The cost: a spinlock held while seven Strings are copied with interrupts off (F2-2), confusing review trails (B1-09), and a false "protected" impression. *Check:* when auditing a lock, ask what the second context is; where there is none on a platform, use a platform-split type (`ring_index_t`) and say why; do not remove synchronisation before the context map (B1-08) proves single ownership on every board using the code.

### B1-12 Critical section around a call that needs the tick, blocks, allocates or touches the radio
- Home: §3.3 Deadlocks (new bullet) and Appendix B.4 (new rule)
- Status: new (RACE-06 covers timer callbacks only; no rule for critical sections)
- Rows: 11 | Yield: high
- Evidence:
  - N-16 (up#1102 4.5, catalogue, backlog): Radio.Send inside taskENTER_CRITICAL reaches SX126xWaitOnBusy delay(1); tick masked, loop hangs.
  - up#777: the SPI guard (taskENTER_CRITICAL around Radio calls) that introduced N-16.
  - F2-3: Radio.Send/StartCad/startRadioReceive inside taskENTER_CRITICAL at three sites; 1000 spins with BASEPRI masked, possible list corruption.
  - F2-1/F2-2 (concurrency-map 104, 253): seven String assignments (realloc) in a critical section: masks SysTick/SoftDevice on nRF52, nests on the heap spinlock on ESP32.
  - up#781 RACE-01: String members in pendingDisplayMsg written from ISR context; later spinlocked.
  - C-13 (review-fork s5): nothing that delays, allocates, logs or talks to the radio inside taskENTER_CRITICAL.
- Draft:
  - **A critical section must contain only straight-line memory work:** `taskENTER_CRITICAL` masks interrupts (BASEPRI on nRF52) and freezes the tick; a library call inside it that polls with `delay()`/`vTaskDelay` can never expire (N-16 hang; the guard was itself the fix for the SPI race, up#777), and `String` assignment (realloc) inside it blocks SysTick and SoftDevice on nRF52 and can wait on another core's heap spinlock on ESP32 (F2-1, F2-2). The fix is `vTaskSuspendAll`/`xTaskResumeAll` or a mutex around the radio call, and a POD snapshot for display text. *Check:* for each `taskENTER_CRITICAL`/`portENTER_CRITICAL`/`BF_LOCK`-style region, list every call in it and its callees (Radio.*, SPI transfer, `delay`, `String`, `printf`, `malloc`); bounded interrupt-off time target (about 1 ms per SPI payload was noted as already too long, F2-3).
- Grep:
  ```
  taskENTER_CRITICAL|portENTER_CRITICAL
  Radio\.(Send|Rx|StartCad|Standby)|startRadioReceive
  ```
- Flags/tools: scripted check that no `delay(`/`String`/`printf`/`Radio.` appears between ENTER and EXIT in the same function; bench test with a held-busy radio (SX126xWaitOnBusy 1000 spins).

### B1-13 A concurrency fix that created a new defect (fix-of-fix)
- Home: NEW SECTION "3.9 Verifying the Concurrency Fix Itself"
- Status: new
- Rows: 4 | Yield: medium
- Evidence:
  - audit#30 / C1: `addRingPointer(volatile int&)` could not bind std::atomic, one call inlined; atomic conversion broke a helper.
  - up#781 RACE-02: first fix `std::atomic<int>` then reverted to `volatile int`, later `atomic<uint8_t>`; PR #779 superseded by #781.
  - TXP-W1b: claim of the picked TX slot; advisor found a loop-gate and claim race and an nRF52 async CAD stale result reuse in the fix.
  - N-18: the SEC-02 format-string fix (`printf("%s", temp)`) made Print::printf malloc for outputs over 64 B on every log line; heap churn starved NimBLE mbufs, CONNECT_IND unanswered.
- Draft:
  - **Re-test the fix's own side effects on every platform:** atomic types break helpers that take `volatile T&` (compile break or silent inline), a lock added for one context becomes the hang for another (B1-12), and a security fix on the logging path changes allocation behaviour in a different subsystem (N-18). *Check:* after any concurrency or hardening fix compile every env, grep for helpers taking the changed type by reference, run the bench soak with BLE and logging on, and give the fix its own advisor pass; MeshCom's first advisor pass returned REWORK on most waves.

### B1-14 SPSC ring: producer ignores `used`/full, second producer or second consumer appears
- Home: §17.1 SPSC vs. MPMC Queue Safety
- Status: extends (§17.1 states the SPSC contract and the memory-order flag; the rows add the producer-side full check and the web page that reads a ring designed for one consumer)
- Rows: 20 | Yield: high
- Evidence:
  - F2-14 (concurrency-map, formal, up#1337): queueExtern writer never checked `used`; wrapped onto the slot the consumer was sending, spliced JSON, newer packet dropped.
  - RACE-01 (code-audit-20260626): `used` published as plain bool; fixed with atomic release/acquire, producer check still missing (fix-of-fix).
  - DR-18b: queueExternAck called from the loop made two tasks pick the same slot with an unlocked int increment.
  - EXTUDP-STATUS-01 / EXTUDP-ack: OnRxDone must never send on the EXTUDP socket; only the radio-side ring is allowed (source pin test).
  - WM-01 / WEB-04 / N-37 / 190: web messages page read the phone's BLE cursor or the 20-slot own_msg_id ring shared with positions, ACKs and pongs; page empty or delivery ticks lost.
  - up#1147: MHeard burst overwrote config frames in the BLE command ring after long uptime.
- Draft:
  - **A ring with a documented producer/consumer count is violated by the next caller:** the EXTUDP 2-slot ring was designed single-producer (LORA task); a new caller from the loop (DR-18b), a writer that overwrites a slot the consumer is mid-send from (F2-14), and ESP32/nRF52 context differences (extqueue model) produced torn, duplicated or silently dropped frames. *Check:* document the number and context of producers and consumers at the ring's declaration; require the producer to read `used`/free first and to count drops (`externQueueDrops()`); grep every caller; pin with a source test that forbids the forbidden context from calling the sender (EXTUDP-STATUS-01).
  - **A second consumer must have its own cursor:** the web messages page that followed the phone's read cursor (WM-01, row 190) or a ring recycled every ~20 frames (WEB-04, N-37) lost data whenever the phone drained it. *Check:* any reader that is not the owner of a ring gets its own scan state or a separate history; ring capacity is sized for a whole burst with `static_assert` (BLE-RING-1157, 3072 B) and overflow is reported (RING_OVERFLOW).
- Grep:
  ```
  queue.*push|queue.*enqueue|queueExtern|externQueue
  occupied|in_use|\bused\b
  ```
- Flags/tools: TLA+ extqueue (NoTorn NoDup NoSilentDrop); regression with the old writer (`EXTQ_OLD_WRITER`).

### B1-15 Stale generation or slot-owner applied late (late task overwrites or frees a newer holder)
- Home: NEW SECTION "3.7 Check-Then-Act, Stale Generation and Re-entrancy"
- Status: new
- Rows: 16 | Yield: high
- Evidence:
  - FORMAL-NETCON-MARK (up#1339): preempted handshake task stores its old generation as rx mark; new holder looks silent and is preempted; session installed on a shut-down socket; shutdown() hits a reused fd.
  - FORMAL-NETCON-DEADINSTALL / FOREIGNSHUT: verified preempted holder installed its closed socket as session; shutdown hit a new connection that reused the fd number.
  - TM-46b / up#1162: late AsyncTCP disconnect of an old upload session aborted the new one; fixed by session generation captured by value.
  - TM-46 (4 rows): loop read millis() just before async_tcp stored a newer value; unsigned delta ~2^32 aborted healthy uploads; signed deltas plus volatile.
  - b06a6907 / P-0168: takeover race on reads; fix HMAC login takeover plus reads under mutex.
  - test_net_console_gate: a late old task must not overwrite or free a newer holder.
- Draft:
  - **Every deferred action on a slot, socket or session carries the generation it was created for, and checks it atomically with the effect:** a task preempted between "I hold the slot" and "I mark/free/install" wakes with a stale view. `markRx` and `freeSlot` are allowed only for the current holder, checked and stored under the same lock (`netConsoleSlotMark`, `netConsoleSlotMayFree`); OTA disconnect handlers capture the session generation by value (TM-46b). File descriptors are numbers that `accept()` reuses: `shutdown(fd)`/`close(fd)` by a stale owner hits an unrelated socket. *Check:* for each handle-like resource (fd, session id, slot index, ring generation) find every late actor (timer, disconnect handler, auth task) and require compare-generation-then-act in one critical section; model with TLA+ (netconsole) including preemption between check and use.
  - **Cross-task time comparisons use signed deltas:** reading `millis()` before another task writes a newer timestamp makes `(uint32_t)(a - b)` wrap to ~2^32 (TM-46, up#1162). *Check:* every delta between a timestamp written by task A and a clock read by task B uses `(int32_t)` or captures the clock after the shared read.
- Flags/tools: TLA+ netconsole (`netconsole_was_deadinstall`, `_was_foreignshut`); host test with injected clock and millis wrap.

### B1-16 BLE phone queue: silent drop, stale frames across sessions, unbounded callback result
- Home: NEW SECTION "3.7 Check-Then-Act, Stale Generation and Re-entrancy"
- Status: new (§8 BLE security has no queue/session lifecycle entry; §3.5 only says check xQueueSend)
- Rows: 12 | Yield: high
- Evidence:
  - BLE-QDROP-01 (formal): full phone queue (5) dropped a frame silently, xQueueSend result ignored; nRF52 FIFO bytes already consumed.
  - BLE-STALE-01 / f4d66451-STALE: item queued in connection k applied in connection k+1, old hello set isPhoneReady for the new central.
  - N-38 / BLC-race: reconnect between two loop passes leaves no edge; new central inherits isPhoneReady==1 and skips hello and PIN.
  - phone_link (applink s6): a BLE link-down edge ends the session only if BLE owns it and no new link is up.
  - BLE-N1..N4: drain popped the frame before send and ignored the result; Bluefruit write() returns 0 on a full queue.
  - bletask.tla: invariants NoLostFrame NoTornFrame NoEmptyItem NoStaleSession.
- Draft:
  - **A queue between the BLE host task and the loop needs three properties:** drops are counted and visible (check `xQueueSend`, count in the callback, log once per pass, `qdrop` in the BLE debug line), items carry a session generation checked before the command runs (`bleQueueAccept`), and per-session flags (`isPhoneReady`, config flags) are reset in `onConnect`/`onDisconnect`, not on a loop-observed edge that a quick reconnect skips (N-38, BLC-01..03). The drain pops only after a successful send and retries up to a bound (BLE-N1). *Check:* trace `isPhoneReady` and every per-session flag through a disconnect plus reconnect inside one loop pass; confirm `xQueueSend` results, queue-creation results and one definition of the queue item type (BleQueueItem existed in three copies).
- Grep:
  ```
  xQueueSend\(bleQueue|bleQueue
  isPhoneReady
  ```
- Flags/tools: TLA+ bletask; `test_ble_session` with the legacy mode red (`BLE_QUEUE_LEGACY=1`).

### B1-17 Plain flags written by a library host-task callback and read by the loop on the other core
- Home: §3.1 Race Conditions on Shared Data and §12.3 ESP32 Dual-Core Safety
- Status: extends (§3.1 lists boolean flags generically; the control path of a BLE stack is not named)
- Rows: 3 | Yield: medium
- Evidence:
  - F2-8 (concurrency-map F2-8, review-dir-1): NimBLE core-0 callbacks write deviceConnected, g_ble_conn_handle, config_to_phone_prepare, conffin_sent as plain vars; loopTask on core 1 reads them; stale handle disconnects the wrong peer, config storm twice.
  - AppLink-risk1: onDisconnect reading the owner while the loop switches it to PL_NET; few-instruction window, accepted residual risk.
  - (also 260, same finding in review-dir-1.)
- Draft:
  - **Data path correct, control path not:** the BLE payload went through `bleQueue`, but the connection state around it did not (F2-8). *Check:* list every variable a host-task callback writes and who reads it on the other core; require atomics, an event posted through the same queue, or a documented accepted window with its worst case.

### B1-18 Re-entrancy: a hook or callback mutates a slot or buffer while the owner is mid-operation
- Home: NEW SECTION "3.7 Check-Then-Act, Stale Generation and Re-entrancy"
- Status: new
- Rows: 7 | Yield: medium
- Evidence:
  - DM3-F4 / F4 (msgstore): receive hooks mutate the slot table while msgstoreLoop is inside deliver(); loop then did attempt++ and COOLDOWN on a just-freed slot (resurrection).
  - 1d5b4b29 (msgstore): mailbox hooks across tasks without lock; env callbacks run unlocked on a snapshot that is re-validated.
  - SNF-GW-02 test_msgstore: re-entrant ack during deliver() must leave the slot free; locks balanced, never nested.
  - up#781 RACE-04: Radio.Rx() right after the RX double-buffer swap lets a new OnRxDone fire re-entrantly and overwrite rxBufIndex.
  - BP-M5: bpRoute resets state after send while addMessage spins lv_task_handler 100 ms and re-enters sendMessage.
  - BULK-A3a-reent: beeper alarm glue re-entrancy item found in advisor round 2; test that failed before.
- Draft:
  - **Callbacks into the owner's state during a long step:** `env->deliver()` runs user code or a transport that can ack, free or re-store the same slot; the code after it must not assume the slot is as it left it. MeshCom's fix is a per-slot generation counter snapshotted before the call, a stack copy for the callback, and re-validation afterwards. The same holds for a function that spins the UI event loop (`lv_task_handler`) and can re-enter the sender (BP-M5), and for an RX buffer that is re-armed before the previous frame is copied out (up#781 RACE-04). *Check:* for each callback invoked from inside a loop over shared slots, list what it can change, snapshot-and-revalidate with a generation, and write a test where the hook frees the slot.
- Flags/tools: fake environment in the unit test that checks lock balance and hooks that re-enter (test_msgstore).

### B1-19 Plain `volatile`/bool flags between ISR or radio callbacks and the loop; multi-flag state without one critical section
- Home: §5.1 ISR Context Violations (new bullet) and §3.1; Appendix B.4 RACE-01
- Status: extends (RACE-01 says `volatile` alone is unsafe; no rule for pairs of flags, lost wakeups, test-then-set, `|=` lost updates, and platform-split flag types)
- Rows: 29 | Yield: high
- Evidence:
  - up#777 (field): OnRxDone during CAD calls Radio.Rx(), aborts CAD, cad_in_progress never cleared; silent freeze after about 14 h MTBF.
  - up#781 RACE-05: four CAD flags written by four callbacks plus the loop; volatile gives no multi-flag atomicity, lost wakeup, CAD deadlock.
  - F2-7: bEnableInterruptReceive and receiveFlag atomic per field but not as a pair; spurious RX_OTHER_ERROR or a dropped DIO1 edge (TLA+ rxflags NoDeaf, NoRxInTx).
  - F2-16: gKeyNum written by a GPIO ISR and cleared by the loop is neither volatile nor atomic; -Oz may cache it, a button press ignored.
  - F2-9: `g_task_event_type |= X` on a volatile from callback task and timer task: lost-update read-modify-write.
  - F6-2 / B-3: pulseTimes/pulseIndex only volatile; transmissionState left volatile with 7 duplicate `extern volatile int` declarations.
- Draft:
  - **A flag set in an ISR or radio callback and cleared in the loop is a state machine, and state machines need one atomic state word or one critical section:** per-field atomics are not pairwise atomic (F2-7), volatile gives no ordering on dual core and no atomic read-modify-write (`|=`, `++`, test-and-clear: F2-9, F2-19b, F2-17), and a callback that aborts an operation (OnRxDone aborts CAD) must reset the flags the waiter waits for (up#777: reset in OnRxDone, OnRxTimeout, OnRxError). Plain non-volatile globals written by an ISR can be cached in a register under -Oz (F2-16, audit#33). *Check:* for each ISR/callback-written flag list every writer and every reader-clearer; require a single atomic state variable with compare-exchange, or snapshot-under-critical-section with transitions outside; require every abort path to reset the dependent flags; for each wait loop on a flag ask whether a callback can complete without setting it (CAD safety timeout `CAD_SAFETY_TIMEOUT` as backstop).
  - **Counters shared across contexts are atomic or accepted by name:** SL counters, `onrxdone_max_ms`, `ch_util_*`, OR-STAT histogram buckets are `std::atomic` in MeshCom where they feed decisions, plain where the worst case is a wrong statistic (F2-15, F7-M3).
- Grep:
  ```
  \bvolatile\b
  cad_in_progress|cad_done_flag|receiveFlag|transmissionState
  \|=\s*[A-Z_]+;.*g_task_event_type
  ```
- Flags/tools: TLA+ rxflags (`rxflags_today_stall_norxintx.cfg` expected-red); `-Wunused-variable` will not find write-only globals, use a reader grep.

### B1-20 Printing, logging or delaying in an ISR, radio callback or host-task callback
- Home: §5.1 ISR Context Violations
- Status: extends (§5.1 has Serial.print in ISR; the rows add nRF52 callback tasks with tiny stacks, USB-CDC blocking and host-task logging)
- Rows: 14 | Yield: high
- Evidence:
  - up#332 / #332 (user report): Serial.print inside setFlagReceive()/setFlagSent() ISRs caused recurring ISR/WDT crashes "since early versions".
  - audit#40 / B1/C2: Serial.printf inside the RX ISR path, always compiled in; gated by `LORA_ISR_DEBUG`.
  - up#790: Serial.printf in the OnHeaderDetect handler unreliable on nRF52; log moved to OnRxDone.
  - PRINTFDEB-CDC: printfdeb on nRF52 blocked endlessly in Adafruit_USBD_CDC::write() when the TX FIFO was full, turning a loop freeze into a timer-task freeze; bounded 20 ms wait then discard.
  - f79edaed-stab03: onConnect/onAuthenticationComplete called printfdeb inside the NimBLE host task (3072 B stack); copy to static buffers, volatile flag, loop prints.
  - UP-02: two delay(40) calls on the LoRa RX path per position beacon.
  - row 93: raw frame capture from the radio callback needs ~900 B stack (nRF52 timer task 1 KB) and ~48 ms serial.
- Draft:
  - **ISR and radio-callback code sets flags and copies bytes; it does not print, delay or wait on a peer:** serial printing blocks when the FIFO is full or no USB host drains it (CDC-01, PRINTFDEB-CDC, row 40: OnRxDone p50 77.9 ms until a 2048 B serial TX ring), so a debug line in a callback becomes a freeze of whatever task owns the callback (timer task in MeshCom). The nRF52 timer-service task has a 1 KB stack, so even a short printf can overflow it (rows 93, 170). *Check:* for every function reachable from `attachInterrupt`, `OnRxDone`, `OnTxDone`, `OnHeaderDetect`, BLE callbacks, grep `printf|Serial\.|printfdeb|delay\(|lv_task_handler|vTaskDelay`; allow only behind a compile-time debug macro that is defined somewhere (see B1-10); move output to a capture ring drained from the loop (captureDrain) and report overflow (`CAPTURE_DROPPED`).
- Grep:
  ```
  IRAM_ATTR|attachInterrupt|OnRxDone|OnTxDone|OnHeaderDetect|setFlagReceive|setFlagSent
  printfdeb|Serial\.print|delay\(
  ```
- Cross-reference: F1 owns the SPI/I2C collision aspect of the same callbacks (B1-29).

### B1-21 Flash, NVS or filesystem write from the timer-service task or a request handler
- Home: §12.2 nRF52840 Flash Write Safety (new bullet) and §3.1
- Status: new
- Rows: 8 | Yield: high
- Evidence:
  - N-21b (catalogue, bench): LittleFS writes from the nRF52 timer-service task crash the board into a reproducible boot loop; filesystem only from the loop task.
  - M5 (advisor-dm-store-and-forward): SendAckMessage runs in the timer task and does node_msgid++ plus save_settings().
  - workflow-notes (nRF52 filesystem writes): "reproduced boot loop".
  - up#805: commandAction runs save_settings() (flash erase masks interrupts 85-90 ms per page) and resetExternUDP() inside the HTTP handler with the TCP socket open; deferred flags `bPendingSaveSettings`.
  - B9: config import restarted the node from the web handler context (inferred); restart from the main loop.
- Draft:
  - **Persistent writes belong to the loop task, and never run from OnRxDone or an HTTP handler:** an ACK path that mints an id by `node_msgid++; save_settings()` in the nRF52 timer task writes flash from a context that the filesystem forbids (N-21b boot loop); the fix is deferral to the loop and ids minted from `millis()` (M5). A flash erase masks interrupts for 85-90 ms per page, so doing it inside a network handler hangs the socket (up#805). *Check:* `grep -rn 'save_settings\|LittleFS\|InternalFS\|preferences' src` and walk each caller up to its task; deferral flags (`bPending...`) are processed in the loop; a restart or reconfigure triggered by a request is performed after the response.
- Grep:
  ```
  save_settings\(|InternalFS|LittleFS|Preferences
  ```

### B1-22 Non-reentrant shared static state: libc, one library parser, one scratch buffer, one shared handle
- Home: Appendix B.4 RACE-08 (covered) and §3.1
- Status: extends (RACE-08 lists the libc functions; the rows add a shared RX scratch buffer, a library match state and a shared Preferences handle)
- Rows: 8 | Yield: medium
- Evidence:
  - CA-localtime (code-audit-20260508): localtime() instead of localtime_r in time_functions.cpp.
  - UDP-D6 / f4f541d5: nRF52 UDP handler parsed into the shared LoRa RcvBuffer that OnRxDone fills in another task; fixed with a static receive copy per handler.
  - F5-regex: one file-scope MatchState shared by radio, UDP, web and BLE paths.
  - MEM-03: global strExtOutput accumulator is non-reentrant.
  - D1-04 W3 / neo-19: one shared global Preferences handle: sanitize_loaded_settings() called save_settings() whose end() closed the outer handle; half of the settings reset every boot.
  - audit#29,83,89: localtime, CSMA global state, web session table without mutex.
- Draft:
  - **Static or shared scratch state reached from more than one task:** `localtime`, `strtok`, a library match state, the radio RX scratch buffer and a global Preferences handle each carry hidden state; the reentrant variant or a private copy per entry point fixes it. The Preferences case is not preemption but re-entrancy (an inner `end()` closes the outer handle); the suite hid it by compiling the function out. *Check:* `grep -n 'localtime(\|gmtime(\|strtok(\|strerror(\|rand('`; every file-scope buffer or parser state that two transports use gets a per-caller instance (the "one parser instance per transport" rule); any function that opens and closes a shared handle is checked for nested calls.
- Grep:
  ```
  localtime\(|gmtime\(|strtok\(|strerror\(|\brand\(
  ```

### B1-23 Library host-task and callback contract violated: NimBLE/Bluefruit callbacks, lifecycle and teardown races
- Home: §17.2 Callback Registration Safety
- Status: extends (§17.2 covers pointer atomicity and null checks; the rows add callback execution context, buffer lifetime and library-side teardown races)
- Rows: 23 | Yield: high
- Evidence:
  - AU-19 (field, many rows): NimBLE ble_hs_timer_reset deinit zeroes the callback of an esp_timer event already queued; host task calls NULL (PC 0) during BLE pause, 2 in ~35 pauses; fixed by build-time patch (412 cycles clean).
  - NB-06 / nimble#3: nimble_port_stop returns before the old host task deletes the global host_task_h; the old task deletes the new one.
  - Bluefruit write callback (rak-settings-ram-plan): data points at a heap long-write buffer valid only during the callback; staging copy with odd/even sequence counter.
  - NB-F11 / F2-12b: if rtos_malloc fails the deferred callback runs inline in SoftDevice event context; delay(1000) inside the callback blocks the shared Bluefruit Callback task.
  - acc07d31-F1: length from the live value but data from a heap copy; failed copy made memcpy read NULL in the NimBLE host task.
  - C23 (code-quality-2.0): library contract misread, 14 rows (readData len by value, NTPClient forceUpdate flushes the shared socket, CDC write spins while DTR set, sd_softdevice_disable from loop hangs).
- Draft:
  - **State the context of every library callback and respect it:** the NimBLE host task (3072 B stack) and the Bluefruit callback task run application code; they must not print, delay, take long locks or assume a buffer outlives the call. Library lifecycle code has its own races: `nimble_port_stop` returns before the old task finished, a deinit zeroes a callout that an `esp_timer` already queued (AU-19), force-deinit panics on S3 only (AU-WEBGUI). The fork answers with numbered build-time patches (`tools/nimble_patch.py`) plus a pause/resume cycle test. *Check:* for each callback list the library thread it runs on, its stack size and what the library guarantees about the buffers; test BLE pause/resume 400 cycles on every ESP32 variant; when a patch is added verify its rationale against the actual pool or timer (NB-F5: the patch blamed the wrong pool); record the library line in a comment (C23).
- Grep:
  ```
  NimBLEDevice::deinit|esp32BlePause|nimble_port_stop
  onWrite|onConnect|onDisconnect|bleuart_rx_callback
  ```
- Flags/tools: cycle soak on bench hardware (panic at cycle 36 unpatched, 0 in 412); ESBMC/TLA+ model for the NimBLE write queue (parked, FORMAL-ATTW-SPLIT).

### B1-24 Library-owned thread contracts: lwIP tcpip thread, WiFi task, DNS callbacks
- Home: §17.2 Callback Registration Safety and §22 (network)
- Status: new
- Rows: 11 | Yield: high
- Evidence:
  - IDF-3/8, up#1333, up#1349 (9696a3ba): `dns_gethostbyname` called from the loop and the AU task outside tcpip_thread with TCPIP_CORE_LOCKING off; fixed by `mc_dns` via `tcpip_callback` plus a semaphore.
  - AE-03: arduino-esp32 hostByName callback wrote the caller's stack after a 15 s timeout; patched with a static slot guarded by a request id; residual window documented.
  - TM-34-LOOPAPI / row 36 / row 427: `WiFi.getMode()`/`esp_wifi_*` from the loop waits on the WiFi task and blocked the loop 2.7-2.9 s per boot while scanning; use STA_START/STOP events.
  - NMTU-01 (e6d28658): AP_START races netif_add, so the MTU hook placed on STACONNECTED; pin test.
  - lwip-cfg (formal-libs): our configuration runs TCPIP_CORE_LOCKING off; "DNS API thread safety" item.
- Draft:
  - **Call library APIs from the thread the library requires:** with lwIP core locking off, raw DNS or netif calls from the loop or an update task are only safe through `tcpip_callback`; asynchronous callbacks must not write into a caller stack after a timeout (AE-03); WiFi driver queries from the loop block while the driver scans (TM-34). *Check:* list calls into `dns_*`, `netif_*`, `esp_wifi_*`, `WiFi.*` per task; require the thread contract in a comment; callbacks use a static slot with a request id, not a caller stack address; the loop never calls a driver API that can wait for the WiFi task.
- Grep:
  ```
  dns_gethostbyname|hostByName|esp_wifi_get_mode|WiFi\.getMode
  ```

### B1-25 ISR enabled before the structure it reads exists (peripheral begin/resize race)
- Home: §5.1 ISR Context Violations
- Status: new
- Rows: 5 | Yield: high
- Evidence:
  - CDC-02 (bench, 9 of 30 port opens crashed): HWCDC::begin() enables SERIAL_IN_EMPTY; setTxBufferSize(4096) after begin() deletes and recreates tx_ring_buf, NULL in between; assert in xRingbufferReceiveUpToFromISR; reboot loop on port open.
  - Fix: size the ring before the first begin(), once-flag for a second begin; 0 of 80 opens after.
- Draft:
  - **Resizing or re-creating a buffer after the peripheral's interrupt is enabled:** the ISR dereferences a NULL ring for a few lines of boot output. The crash is host-dependent (a host that polls the port open at the wrong moment). *Check:* for each driver `begin()`/`setXBufferSize()`/`end()` sequence, confirm size and allocation happen before interrupts are enabled; never resize a buffer a live ISR reads; test with a host that opens the port in a loop during boot (80 opens, 0 crashes).
- Grep:
  ```
  setTxBufferSize|setRxBufferSize|Serial\.begin|Serial\.end
  ```

### B1-26 Object freed, uninstalled or deleted by one task while another task still uses it
- Home: §21.2 Callback Dangling Reference (cross-reference §12.3)
- Status: new (as a concurrency entry; §21 covers lifetime)
- Rows: 5 | Yield: medium
- Evidence:
  - tdeck-C2,C3,C5 / TM-03 (esp32_audio.cpp): semaphore given right after task creation guards setup not playback; second message frees decoder buffers under the reader.
  - audio_set_mute (lvgl-i2s-teardown): `i2s_driver_uninstall()` from loopTask while the audio task may be in `audio.loop()`/`i2s_write` on the same handle.
  - C1,C2,C3 (tdeck-handover): audio task priority 50 clamped to 24; i2s_driver_uninstall from the LVGL handler while the task is in i2s_write with portMAX_DELAY.
- Draft:
  - **Teardown from a different task than the user:** a guard released before the protected work starts guards only the setup (TM-03); an uninstall from the UI task races a driver call in the worker. *Check:* the owner task performs the teardown (mute through `setVolume(0)` or wait for the task to be suspended); the guard is held for the whole use; one task owns a driver handle.

### B1-27 Binary semaphore used as a mutex, `portMAX_DELAY` takes, and discarded take results
- Home: §3.2 Priority Inversion and §3.3 Deadlocks
- Status: covered (only new evidence; checklist text and RACE-04/05 exist)
- Rows: 7 | Yield: medium
- Evidence:
  - G15 (tdeck_main.cpp:113): binary semaphore as the shared TFT/SD/LoRa SPI mutex taken with portMAX_DELAY; a lost holder wedges LVGL with no diagnostic.
  - CA-RACE01 / F6-rules-race: 3 binary semaphores plus 4 portMAX_DELAY take sites (nrf52 api_functions:262, audio, display flush).
  - up#1115 8.9: SPI2 guard turned into a mutex for priority inheritance between audio and loop.
  - RTOS-01: xSemaphoreTake(semaphore, portMAX_DELAY) hangs the task if never given.
  - F1-21: documentation claim of "one mutex" undercounted, also 3 binary semaphores.

### B1-28 Mutex recreated while held, or given by a task that never took it
- Home: §3.3 Deadlocks (CONC-19 bullet)
- Status: covered (only new evidence; adds the s_hs_running clearing and the closing of a live fd)
- Rows: 6 | Yield: medium
- Evidence:
  - CONC-19 (several rows): stopNetConsole recreated s_mutex without taking the old one.
  - F2-10: teardownClient gives a mutex its caller took; recv(s_fd) unlocked while authTask closes/reassigns the fd; s_hs_running never cleared so later connects were rejected until reboot.
  - up#1102 3.11: handle leaked, authTask could still hold the old mutex.

### B1-29 Shared bus or driver used from two contexts with an advisory flag or a partial lock (concurrency aspect; collisions belong to F1)
- Home: §6.1 SPI Bus Contention Between Devices
- Status: extends (§6.1 covers SPI contention; the rows add the TOCTOU "advisory" guard, partial locking and driver register clobber)
- Rows: 25 | Yield: high
- Evidence:
  - F2-19 / census-A12 (RAK4631): `bSPI_ETH_Active` advisory volatile flag for W5100S versus SX126x; test and `startRadioReceive()` are not atomic; "higher priority" justification false (equal priority); 4 radio-side sites, 0 locks.
  - up#806 (field): LoRa ISR crashed during Ethernet access on the shared SPI bus; SPI bus guard added.
  - census-A13 (T-Deck): mutex guards `disp_flush()` and audio SD reads, but about 33 other `SD.*` calls (6 judged, 4 hazardous) and LoRa SPI take no mutex.
  - TDECK-SPI2 / TM-05 / up#1115 8.10: SD library leaves the SPI2 clock register at its 800 kHz divider; the first TFT flush is lost, 3 of 4; a NOP re-arm transaction as mitigation.
  - C4,G15: raw digitalWrite(SD_CS) outside any bus lock mid-read.
  - CA-SPI-isr: startRadioReceive (SPI Radio.Rx) invoked from the OnRxDone path on nRF52.
- Draft:
  - **A bus guard must be a lock every user takes, not a flag:** an advisory flag (`bSPI_ETH_Active`, `bPendingRadioRx`) cannot exclude a timer task that preempts the loop mid-transaction; a mutex taken by the display flush and audio but not by the other SD users protects nothing; and two drivers that program the same peripheral registers (SD library versus TFT_eSPI on SPI2) clobber each other even under correct locking, so the bus user re-arms its own settings after taking the lock. *Check:* list all users of each bus by task and function (`SD.*`, `Radio.*`, W5100S), require one recursive mutex (or one owner task) around every transaction including chip-select toggles, and a note whether the radio ISR path may start SPI (it must not, B1-20). See F1 for the electrical side.
- Flags/tools: `--spitrace` bus-user counters (edge-sampled proxies only); bench with SD, TFT and audio concurrent.

### B1-30 Convention-only single-owner bus or UI library (no lock, correct only while one task calls it)
- Home: §6.2 I2C Bus Hanging (concurrency note) and §3.1
- Status: new
- Rows: 9 | Yield: low
- Evidence:
  - census-A1: no mutex or timeout on any I2C bus; safety rests on "only the loop task calls Wire"; 64 Wire calls in 10 files, 9 users judged, 0 hazardous today.
  - BMX-REFUTED: claim "RM exec races the sensor loop" refuted; rmDrain() runs in the loop task on both platforms.
  - census-A2/A5: T-Deck keyboard 2-step transactions, 16 `Wire.end(); Wire.begin()` pairs reset the shared clock.
  - lvgl-one-task: LVGL 8.3 has no internal locking; every lv_* call runs on loopTask; only lv_tick_inc and lv_disp_flush_ready are safe without a mutex.
  - AppLink on RAK: one listener, no crypto in callbacks, loop task only.
- Draft:
  - **A single-owner convention is a latent defect with a documented condition:** it holds until one new task, timer or BLE callback touches Wire, LVGL or the shared UART (census-A16: Serial1 is both GPS and SOFTSER on nRF52). *Check:* write the owner rule in the module header, add a source pin that no second context calls the API (grep `xTaskCreate` neighbours), or add one `i2c_lock`; before moving a call into a task, re-run the user census.

### B1-31 Loop-task stall starves a single-slot radio RX or a slow consumer
- Home: NEW SECTION "3.8 Execution-Context Map and Premises"
- Status: new (§3.4 watchdog and §3.6 polling do not cover RX loss)
- Rows: 18 | Yield: high
- Evidence:
  - WEB-RX-01 (many rows): a blocking WiFiServer web handler in loop() stalls checkRX for up to 15 s; the SX126x holds one packet, second frame lost, 16 of 44 in the bench arm, 35.6 pp extra loss for a trickling client; fix 4-slot park ring read from the web send wait path.
  - up#1229: slow web/gateway network I/O starves radio processing in the same Arduino loop.
  - m2: single-variable receipt mailbox overwritten while the loop blocks (delay(100) in save_settings, web streaming, W5100S stalls >=20 s); 4-deep ring.
  - NTP-01 / TM-35: stock NTPClient stalled the caller up to 1 s per refresh and forceUpdate drained the shared socket, eating GATE/CONF datagrams.
  - GPS-01: GPS UART drained only every gps_refresh_intervall into a 256-byte ring; discarded NMEA and spliced sentences passed the 8-bit checksum.
  - up#728: RX blind window; Radio.Rx() was called at the end of OnRxDone instead of at the start.
- Draft:
  - **Every single-slot receive buffer needs a worst-case consumer latency budget:** the SX126x holds one packet, a GPS UART ring holds about 2 s, a one-variable mailbox holds one message, so any code in the loop that can block (slow browser, W5100S, flash write, DNS, `delay`) loses the second frame silently. *Check:* list the blocking calls in the loop and their bounds (web send 15 s budget, hostByName 31 s, startExternUDP delay(2000)), compare with each buffer's depth in time, and either park the data from the blocking path's wait hook, drain every loop pass, or move the blocking work to another task. Re-arm the receiver first in the callback, then copy (up#728).
- Grep:
  ```
  delay\(|hostByName|WiFiClient::write|client\.print
  ```

### B1-32 Task priority, pinning and stack on the wrong core or beyond configMAX_PRIORITIES
- Home: §12.3 ESP32 Dual-Core Safety and Appendix B.4 RACE-07
- Status: extends (RACE-07 covers float pinning; the rows add silent priority clamping, equal-priority LORA/loop swapping, and unpinned tasks that run radio code)
- Rows: 10 | Yield: medium
- Evidence:
  - C1 / TD-AUDIO-PRIO / TM-02: audio task created at priority 50, configMAX_PRIORITIES 25, silently clamped to 24 (highest), above WiFi/BT and preempting loopTask; fixed to priority 3.
  - C-01b: SX126x-Arduino `#ifndef TASK_PRIO_NORMAL` cannot see an enum, macro 1 beats enum 2; LORA task same priority as loop and never preempts.
  - F2-20 (8 xTaskCreate sites, only 2 pinned): unpinned prio 20-24 tasks call checkRX/OnRxDone with ringBuffer and BLEtoPhoneBuff concurrently with loopTask; gpsData doubles tear.
  - CA-RACE07: float tasks not pinned (t-deck-pro peri_gps).
  - row 248: missing notification file falls back to synchronous play_cw = 1100 ms freeze.
- Draft:
  - **Priority and affinity are part of the concurrency contract:** `xTaskCreate` with a priority at or above `configMAX_PRIORITIES` is silently clamped to the highest (C1); a library priority macro can beat an enum (C-01b); unpinned tasks that touch shared rings or FPU state land on either core (F2-20, RACE-07). *Check:* print the effective priority and core of each task at boot; grep each `xTaskCreate*` for a literal priority above 24 and for missing core pin; verify the library macro that wins by compiledb.
- Grep:
  ```
  xTaskCreate(PinnedToCore)?\(
  configMAX_PRIORITIES|TASK_PRIO
  ```

### B1-33 ISR placement rules applied wrongly: IRAM_ATTR/DRAM_ATTR, PSRAM, nRF52
- Home: §5.2 Missing IRAM_ATTR on ESP32 and Appendix B.7
- Status: extends (§5.2 says ESP32 only; nRF52 handlers have no IRAM_ATTR and the rule's applicability is undocumented)
- Rows: 4 | Yield: low
- Evidence:
  - census-structure (ISR census): only 2 ISRs with IRAM_ATTR in the tree (`wind_counter.cpp:31 windIsr`, `t-deck/tdeck_main.cpp:100 ball_isr`); byte_fifo.h states nothing carries IRAM_ATTR.
  - CA-ISR-iram / ISR-03: nrf52_main.cpp interruptHandle1/2/3 lack IRAM_ATTR (nRF52, where the attribute does not apply).
  - PSRAM-ISR (backlog-journal 3.8m): PSRAM access from ISR context crashes the ESP32; design rule for a heap ring.
- Draft:
  - **Apply the ISR memory rules per platform:** on ESP32 every ISR and every function it calls is `IRAM_ATTR` and its constant data `DRAM_ATTR`, and data it touches must not be in PSRAM; on nRF52 the attribute does not exist and the equivalent rule is "no flash write, no print, short" (B1-20, B1-21). *Check:* list ISRs per platform; for ESP32 verify the call tree is IRAM and the buffers are internal RAM; do not file a missing-IRAM finding on an nRF52 handler without checking the build.

### B1-34 ISR array writes and polling-versus-edge counting
- Home: §5.1 ISR Context Violations
- Status: extends
- Rows: 7 | Yield: low
- Evidence:
  - audit#38 / B5: GPS ISR increments pulseIndex before storing; bound check before the increment; write past pulseTimes[SAMPLE_COUNT].
  - TM-18 (T-Deck trackball): 10 ms level polling lost about 75% of motion; fixed with edge-counting interrupts.
  - WX-01: PCNT glitch filter (~12.8 us) cannot debounce a reed contact that bounces 0.1-2 ms; GPIO ISR with a 3 ms software debouncer and wrap-safe pulse delta.
  - TD-13: push button fed through the level-compare branch pulsed on every edge, two clicks per press.
- Draft:
  - **ISRs index buffers after the bound check, count edges not levels, and debounce in software:** bounds are checked on the index actually written (`pulseIndex + 1 < SAMPLE_COUNT`); a slow poller of a fast signal loses events, so count edges in the ISR and read them from the loop; the debounce time must exceed the real bounce. *Check:* each ISR that stores into an array re-derives the bound from the write index; each polled input faster than the poll rate gets an edge counter.

### B1-35 ISR-safe API variants used from the wrong context, or non-atomic updates at the hand-off
- Home: §5.1 ISR Context Violations
- Status: extends (§5.1 lists non-FromISR in ISR; the inverse (`FromISR` from a task) and the hand-off `|=` are missing)
- Rows: 3 | Yield: low
- Evidence:
  - F2-13: `xSemaphoreGiveFromISR(g_task_sem, pdFALSE)` called from task context at nrf52_ble.cpp:248 (line 344 correctly uses xSemaphoreGive); works only by tolerance of the port.
  - F2-9: `g_task_event_type |= BLE_DATA` is a non-atomic read-modify-write from callback task and timer task.
  - NB-open: nrf52_ble.cpp:401-402 callback listed as not examined.
- Draft:
  - **`FromISR` is a context statement, not a style:** use the plain API in a task and the `FromISR` API with a woken flag and `portYIELD_FROM_ISR` in an ISR; a task wake-up flag set by `|=` from two contexts needs `fetch_or` or `xTaskNotify`/event groups. *Check:* grep `FromISR`, trace each caller's context; replace `|=` on a shared event word with an atomic or an event group.
- Grep:
  ```
  FromISR
  g_task_event_type
  ```

### B1-36 Lock-order inversion and a task suspended or deleted while holding a lock
- Home: §3.3 Deadlocks (new bullet)
- Status: new (classic; no instance in MeshCom history)
- Rows: 0 | Yield: medium
- Evidence: none in MeshCom history as a defect; general C/C++/embedded knowledge. Nearest design note: GPS-SKY-lock chose a spinlock because `gps_task` is suspended from outside and a mutex could hang (row 73), and FH-heap "BLE mutex ordering" (row 323) was fixed without a recorded inversion.
- Draft:
  - **Lock order and holder lifetime:** with more than one mutex (ring locks, `s_hs_mux`, BLE life mutex, SPI mutex, the library's own locks), define one acquisition order and check that no callback invoked under one lock takes another in reverse; `vTaskSuspend`/`vTaskDelete` of a task that holds a mutex leaves it held forever, so suspension from outside (T-Deck Pro GPS) requires a lock the suspended task cannot hold or a cooperative stop flag. *Check:* list nested `xSemaphoreTake`/lock-macro pairs and callbacks under lock; grep `vTaskSuspend|vTaskDelete` against the tasks' lock use.
- Grep:
  ```
  vTaskSuspend|vTaskDelete
  ```

### B1-37 Races in test doubles and mock servers
- Home: §18.4 Tests That Cannot Fail, and Untested Critical Modules
- Status: new
- Rows: 3 | Yield: low
- Evidence:
  - MCC-T1 / 2c1108e2-mcc: FakeNode race logged a client close as failed auth, 5 of 10 fail order dependent.
  - 937ac144: mock server appended the timer to `_keep_reply_timers` before `start()`; test read the list without lock, flaky stage-2 gate failure; runtime never affected.
- Draft:
  - **A flaky test is a race in the harness until proven otherwise:** record only what was actually sent, start before publish, snapshot under the lock; confirm with ~10 consecutive runs. *Check:* a gate failure that disappears on rerun is triaged for a shared list or a thread without a join before the test is blamed.

## Part 2: Top patterns

**1. An atomic ring index is not mutual exclusion; a multi-step enqueue stays open (N-14, F2-4).** The nRF52 TX ring had a second writer (OnRxDone in the timer-service task) and 16 call sites that wrote `ringBuffer[iWrite]` themselves before calling `addTxRingEntry`. Atomic indices (the "C1 fix", reported done) do not stop two writers interleaving mid-`memcpy`: a relay frame and a user message spliced into one slot, garbage priority, a frame on air. *Check:* list every producing context per ring; require one helper doing slot choice, copy, metadata and index advance under one lock; grep callers that write the slot array directly; flag `idx++` on an atomic. → §17.1 (B1-01)

**2. Check-then-act split over two lock sections (F2-5, BPF2, BLE-N3).** The UDP drain read a generation and peeked under one lock and compared and popped under another; a writer in the gap made a frame go out twice or a never-sent frame get popped. Eviction that relocates an entry broke the "both writers only write len=0" argument and could delete a CRITICAL DM. *Check:* find each look-then-act pair, list every writer that can run in the gap, and require one lock section or a compare-generation-then-act primitive (`bf_peek_gen`/`bf_pop_if`), with a test that fails on the old reader. → new §3.7 (B1-02)

**3. A premise about execution context stated as universal and true on one platform (BPF1, BP-D8, N-15, C-01, F2-20).** "Runs in the loop", "ISR", "higher priority", "single core" were each false somewhere: OnRxDone also runs in the nRF52 timer-service task (prio 2, 1 KB stack) and, on T5-ePaper and T-Deck Pro, in unpinned prio 20-24 tasks; a library priority macro beat an enum so the LORA task never preempts; a guard was removed on the ESP32-only premise. *Check:* build a `function -> {task, priority, core}` table per board family from `grep -rnE 'xTaskCreate|attachInterrupt|xTimerCreate' src` and the compiledb before accepting any "no concurrency" or "idempotent" argument. → §3.1/§12.3, new §3.8 (B1-08, B1-09)

**4. A stale generation or handle applied late (FORMAL-NETCON-MARK, TM-46b, BLE-STALE-01).** A preempted handshake task stored its old generation as the rx mark, so the new holder looked silent; a verified old holder installed its closed socket as the session; `shutdown(fd)` hit a connection that had reused the fd number. A queued BLE item from connection k set `isPhoneReady` for connection k+1. *Check:* every deferred actor (disconnect handler, auth task, timer, queue item) carries the generation it was created for and compares it in the same critical section as the effect; use signed time deltas across tasks. → new §3.7 (B1-15, B1-16)

**5. A concurrency fix that created a new defect, or hardened a variable nobody reads (N-16, F2-6).** Wrapping `Radio.Send` in `taskENTER_CRITICAL` to cure an SPI race froze the tick that `SX126xWaitOnBusy`'s `delay(1)` needed: the loop hung. Seven `String` copies inside the critical section masked SysTick. Separately an audit item "scanFlag -> atomic: done" hardened a variable with zero readers and writers. *Check:* list every call inside each critical section; for each hardened variable name its reader task, writer task and a test that fails without the change; compile every env after type changes. → §3.3, new §3.9 (B1-10, B1-12, B1-13)

**6. Asymmetric locking on tables shared by the radio task and the loop (H3 extended: dedup, mailbox, limiter, relay noise).** On nRF52 the RX callback is its own task, so every table it touches is shared; ESP32 shows no defect because the same code runs in one task. A duplicate message delivered after an acknowledged one reached the field via the unlocked mailbox table (up#1238 1.6). *Check:* per shared object list writers and readers by task, include read-only reporters, free paths and lazy initialisation, and record the accepted worst case for benign races. → §3.1 (B1-05)

**7. Callback context violated: printing, flash writes and waiting in ISR, radio and library host-task callbacks (up#332, N-21b, AU-19).** `Serial.print` in the radio ISRs caused WDT resets "since early versions"; `save_settings()` in the nRF52 timer task boots-loops the board; a NimBLE timer callback was zeroed under an already queued event and the host task jumped to PC 0. *Check:* for every function reachable from an ISR, radio callback or BLE callback grep print, delay, flash and lock calls; keep flash and filesystem in the loop task; cycle-test library pause/resume. → §5.1, §17.2 (B1-20, B1-21, B1-23)

**8. A loop stall loses the second radio frame (WEB-RX-01).** The SX126x holds one packet and a browser trickling a page held the Arduino loop up to 15 s: 16 of 44 frames lost in the bench arm. *Check:* for each single-slot receive buffer compute the worst-case consumer latency; park from the blocking path's wait hook or move the work off the loop. → new §3.8 (B1-31)

## Part 3: Proposed new sections

- **3.7 Check-Then-Act, Stale Generation and Re-entrancy** (after §3.5). Scope: races where the decision and the action, or a late actor and a newer owner, differ in time. P-ids: B1-02, B1-15, B1-16, B1-18. Intro: "A lock around each step is not a lock around the operation. Look for decisions made in one critical section and acted on in another, for deferred actors that wake after the world moved on, and for callbacks that change the slot their caller is still working on."
- **3.8 Execution-Context Map and Premises** (after new §3.7). Scope: which task, priority and core runs which function, per platform, and what blocks it. P-ids: B1-09, B1-31 (B1-08 stays in §3.1). Intro: "Every concurrency argument in this firmware rests on an assumption about where a function runs. Build the map before accepting one, and treat comments and diagrams as unverified."
- **3.9 Verifying the Concurrency Fix Itself** (after new §3.8). Scope: second-order defects of concurrency fixes. P-ids: B1-10, B1-11, B1-12, B1-13, B1-37. Intro: "Nearly every concurrency fix in MeshCom needed a second pass. Check that the fixed variable has a reader and a writer on different contexts, that nothing inside the new critical section blocks, and that no atomic or lock was added where one task owns the data."

(B1-01 and B1-04 stay in §17.1 and §3.1; B1-06 and B1-07 stay in §3.1 and §16.3.)

## Part 4: Unassigned

- AUUX-W1c (from: campaigns-1): shared field reused for two meanings (zlen clobbered by STAGELAN); tagged CONC-RACE but a data-reuse bug, not concurrency.
- F2-taskname (from: catalogue): task created under the wrong name; diagnostics only.
- up#107 (from: issues-1): interleaved console output, cause unconfirmed by the maintainer (echo).
- C09 (from: quality): WDT armed too early; belongs to the watchdog topic, tagged CONC-RACE.
- MERGE-0818, MERGE-0712 (from: release): wraparound-safe millis merge conflicts; time-wrap topic.
- setlog-F7 (from: archive-defects-2 (2nd)): ringmax sampled after the result test; a metric ordering note.
- EXTUDP-STACK, extudp-stack (from: archive-other (2nd)): stack overflow in the loop task; belongs to stack topic.
- AU-14 (from: backlog-2 (2nd)): TASK_WDT 13 s into AU download, cause not confirmed.
- OI-W1 (from: campaigns-1 (2nd)): LVGL ordering and layout rework; not concurrency.
- F3-19 (from: catalogue (2nd)): write-then-bound buffer; bounds topic.
- SEC-05-nRF52 (from: changelog (2nd)): odd-length read; bounds topic.
- 512a82f7-F7 (from: gitlog-1 (2nd)): NimBLE prepare-write queue model; belongs to BLE formal topic.
- up#1102 82 changes, up#553, up#1131 (from: gitlog-2/issues-2 (2nd)): no detail or cause not stated.
- up#791 OnHeaderDetect unreliable on nRF52 (from: prs-1 (2nd)): platform behaviour, not a concurrency defect on its own.
- udp_frame_esp32 stat_newid++ (from: rca-1 (2nd)): over-count latent, unverified.
- CONFLICT-FWDATE (from: release (2nd)): merge note.
- TBEAM1W-PWR-01 (from: suites-3 (2nd)): PA configuration drift, not concurrency.
- Spot-check candidates: row up#777 (cause not stated, assigned B1-19 by the matching up#777 duplicate with cause); up#802/#803 (cause not stated, assigned B1-05, not usable as sole evidence); GWRX-01-nrf52 and BMX-REFUTED (refuted or accepted, assigned as method evidence in B1-08/B1-30); N-18 (security fix side effect on heap, assigned B1-13 though only loosely concurrency); census-A5 (clock reset by Wire.end/begin, "inferred").
- Contradiction to check: F2-10 and CONC-19 are listed as "open" in the concurrency-map rows but "fixed 8faee027" in the journal rows; the Draft uses the fixed state.

## Part 5: Coverage ledger

rows in topic file: 422; assigned: 401; unassigned: 21; patterns: 37 (new 17, extends 15, covered 5; B1-36 has 0 rows, classic with no MeshCom instance)
