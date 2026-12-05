# Patterns: topic W (workflow), 409 rows

Row references: `L<n>` is the line number in `/tmp/audit-research/w2/W-workflow.rows.md` (many rows have no unique id); a named id is given where the row has one. Rows with `(note, unverified)` in the file are marked "(unverified note)" and are never sole evidence.

All patterns are proposed for NEW SECTION "Appendix C: Audit and Fix Workflow Traps" (place after Appendix B), unless a different home is stated. Sub-grouping inside Appendix C: C.1 Diagnosis and measurement (W-01 to W-10), C.2 Verification and fix process (W-11 to W-15, W-33), C.3 Agent and tool traps (W-16 to W-22, W-29, W-30), C.4 Bench traps (W-23 to W-27, W-31, W-32), C.5 Upstream, git and release hygiene (W-28).

## Part 1: Patterns

### W-01 Confident root cause before the discriminating experiment
- Home: NEW SECTION "Appendix C: Audit and Fix Workflow Traps" (C.1); also extends the methodology block (Phase 2 skeptic pass) at the top of the checklist
- Status: extends (the methodology demands a skeptic pass for findings, but not for root-cause theories during diagnosis)
- Rows: 21 | Yield: high
- Evidence:
  - P01 (L183): six verdicts for one defect in one evening; a coexistence theory carried for days, refuted by a 12-boot A/B
  - AU-19-theory (L91): endless-loop lead refuted; real cause was a deinit race, found via addr2line on the kept ELF
  - AU-20-method (L86): static read of an uncompiled `#if` branch; no control run tied slope to pause
  - N-23b (L36): boot hang blamed on N-14; bisect with stashed files gave the identical hang, cause was N-23
  - AU-29/sampling (L268): "good then bad" bisect was sampling of a stochastic crash, not a code change
  - DB0TAW-14 restart analysis (L226): "heap exhausted by RX load" refuted; heap flat at 110-112 KB
- Draft:
  - **Root cause asserted before the experiment that could refute it:** a plausible mechanism read from code is reported as the cause, then carried for days (TD-01 coexistence theory, 12-boot A/B refuted it, L183; six verdicts in one evening, P01; DB0TAW-14 heap theory, L226; AU-19 endless-loop lead, L91; RAK flash_reset "loses settings", L57; TD03 UAF theory, L47; AU-16 MTU/NVS theories, L209; ETH-04 "running three days" taken from the operator, an ms uptime of 28 h proved a reboot, L208). Readings of code that is not compiled into the image are a repeat source (AU-20 read the `CONFIG_NIMBLE_STACK_USE_MEM_POOLS=0` branch, L86; RCA assumed a messages.json reload at boot from compiled-out code, L202). *Check:* for each root-cause claim write down the cheapest experiment that would falsify it before running anything else; require n>=10 runs per arm for a stochastic fault, a second board class, and a control arm; read the preprocessed or compiled branch (map file, `nm`, `addr2line` on the kept ELF), not the source text; when the verdict changes, record the refuted theory and why so it is not re-investigated.
  - **Bisect from the merge-base and tally stochastic outcomes:** the session's starting commit was taken as known-good although it was commit 43 of 62 above upstream and also failed (N-18b, L145; L306); a "good then bad" sequence was sampling of a random crash (AU-29, L268); a boot hang was attributed to the change under test, but stashing it gave the same hang (N-23b, L36). *Check:* a bisect reference is the merge-base or a pristine upstream build, never "where I started"; neutralize known-unrelated faults first; PASS needs the full run count, a FAIL needs 3 tries; tally every run per board, do not generalize one board's timing (V3 erase under 2 s was wrongly applied to T-Beam, L268); before blaming a change, run it reverted.
  - **Check liveness of the thing you blame:** an apparent dead serial RX was a frozen loop task (N-21, L146), a "dead" node was a log gate (see W-06), a timeout was channel load (see W-08). *Check:* read the loop heartbeat/uptime and the reset reason before concluding hardware or driver death.
- Grep: `git merge-base HEAD upstream/dev` (bisect reference); `arm-none-eabi-addr2line -e <elf>` / `xtensa-esp32*-elf-addr2line -e <elf>` on the kept ELF
- Flags/tools: keep the ELF of every failing image; `-Wundef` to expose macros that select a branch

### W-02 Audit row, plan, brief or prior verdict premise never measured
- Home: NEW SECTION "Appendix C" (C.1); also extends the methodology block ("Treat safety-claiming comments as hypotheses") to audit rows, plans and briefs
- Status: extends (methodology covers comments; not audit rows, plan rows, briefs and earlier verdicts)
- Rows: 29 | Yield: high
- Evidence:
  - AUDIT-PREMISE (L73): six of eight optimization audit rows had a wrong premise (4,304 B claimed vs about 1,400)
  - P10 (L189): brief said CONF big-endian (code LSB-first); about 20 occurrences of wrong brief premises
  - CONC-15-18-VERIFY (L42): prior verdict credited CONC-14, whose mechanism does not exist on ESP32
  - PLAN-PORT-1799 (L61): plan named the wrong UDP port and an export command that does not exist
  - DR-24-PREMISE (L69): "ESP32 wedges on failing slot" wrong; WiFiUDP::write only buffers
  - L-10 (L199): approved plan claimed the same echo gap for `::` serial, which already echoes; fix would echo twice
- Draft:
  - **Every audit row, plan row and brief fact is a hypothesis:** six of eight rows in one optimization audit had a wrong premise (R4-02/03 4,304 B claimed vs about 1,400; R1-02 "byte 1 tags the type" false twice; AUDIT-PREMISE, L73), OPT-D5/D6/D8 conclusions were overturned at review (L60), a plan row named the wrong obstacle (C2/C3, L68; L63), the wrong port (1799 vs 1990, L61), a function that is runtime-mutable called constant (W2-02, L70), a buffer merge that would have turned structural policy into logic (R1-02-STEP2, L78), a prior verdict that resolved four findings through a mechanism that does not exist on that platform (CONC-15..18, L42), a dead block comment read as live code (N-09, L43), a "server dedups" claim (L221), a brief that quoted a dead config file (P04, L185). Estimated about 20 wrong brief premises (P10, L189). *Check:* for each claim in a row, plan or brief, cite the file and line that proves it before acting; run `grep` per claim; reproduce "X is broken" on unfixed code before writing the fix (L-10, L199: serial already echoed, fix would have echoed twice; UDP-05-spec, L100); measure stack headroom with the stack tool or call it a guess (L-15, L200); for a claimed saving or bound measure it (MEM-04 headroom trap, L29: the nRF52 verdict rested on a measurement, classic ESP32 did not have the room).
  - **A plan or concept doc that claims coverage it never examined:** concept docs claimed concurrency coverage with no core model (C-13, L143), upstream unmergeability that was an assumption (24 PRs merged, 0 open, C-16, L144), the "prio 4-5 age out" assumption that became own-beacon starvation (L108), an AU heap figure copied from an older bench (80-85 KB claimed, 66-72 KB real, L234), a clock bench whose causes were read from code, not observed (L98, see W-26). *Check:* every numeric or behavioural claim in a concept doc carries its source measurement and date; if the claim is for a platform or board that was not run, say "not measured".
  - **An external report's prescription is a hypothesis too:** the dedup-ring report had the right diagnosis and the wrong remedy (100 to 300) because late returns were reused IDs (L366); a fix was written and proven on hardware, then the issue itself was refuted and the fix reverted (CTY-02, L250); a RAM saving was "computed vs measured" labelled (L246). *Check:* measure the failing quantity before accepting the proposed remedy; label every saving "computed" or "measured".
- Grep: none (method)
- Flags/tools: none

### W-03 Docs, comments and notes state facts the code contradicts
- Home: NEW SECTION "Appendix C" (C.1); related to §17.6 and §18.4 (claims in comments)
- Status: extends (checklist treats safety comments as claims; this covers design docs, help text, wire-format tables and counts)
- Rows: 13 | Yield: medium
- Evidence:
  - dm-s1-F6 (L14): plan notes said hooks only active when mode not off; tree had unconditional hooks
  - setlog-F9 (L18): comments said OnRxDone runs in 1 KB timer task; it runs in 16 KB LORA task
  - DOC-02-HELP (L51): `--help` missing about 60 commands, U+2212 minus made a line unusable
  - L254 (11-wire-format.md 1.5): ACK byte 10 documented 0x00/0x01; all 48 ACK lines in 11 h carry 01 00
  - P06 (L187): 5 of 18 cited line numbers off after one session; docs said 477 cases, gate printed 480
- Draft:
  - **Prose that describes the product differently from the code:** a decision table and the body described different products (L17), a doc sentence "never forwarded twice" while every DUP is uploaded (L15), notes that hooks are mode-gated while the tree has unconditional hooks (L14), comments on the wrong task and stack size (L18), a wire-format byte documented against 48 captured lines (L254), a log-debug doc whose events have no emitter (L255), a command count of 218 vs 217 arms with an invented example (C-08, L140), an RAM tool that hardcodes 7 of 32 targets (C-12, L142), a doc that records a reversed decision and would re-introduce the bug (F8-15, L266), a help text missing about 60 commands with a lookalike minus character that makes the example do nothing (L51, L35), `{NNN}` written for `{NNN` (L322). *Check:* for each documented behaviour, wire byte, count or env list, derive it from the code or a capture and cite function name and ID, not line number; pin counts to a generated file (the gate output); diff help/command text against the real parser; grep docs and examples for non-ASCII dash characters; check that a decision log entry has not been reversed by a later commit.
  - **Stale baselines and line numbers:** 5 of 18 cited line numbers were off after one session, release docs said 477 cases when the gate printed 480, numbers were triplicated across three docs and a retraction was applied only to the long one (P06, L187). *Check:* cite functions and IDs; take numbers from the green gate output; keep each number in one place and link to it.
- Grep: `grep -nP '[\x{2010}-\x{2015}\x{2212}]' docs README* ` (non-ASCII dashes/minus in command examples)
- Flags/tools: generate counts from the build (`pio project config`, suite inventory) instead of typing them

### W-04 Figure computed wrongly: no definition, wrong denominator, biased or confounded sample
- Home: NEW SECTION "Appendix C" (C.1)
- Status: new
- Rows: 25 | Yield: high
- Evidence:
  - P13 (L192): "72 % CRC collisions" was 1.6-2.8 %; "40 % channel utilisation" was about 14 %
  - N-29 (L177): every RX charged full 255 B buffer, channel utilisation 2-4x too high
  - C-02/F1-2 (L139, L265): "3,200 duplicated lines" was the sum of two function sizes; measured clones 220-350 lines
  - COUNT-DEFINITION (L62): "about 18 timer predicates" measured three times with three results
  - LRF-2m (L104): gap median 3.48 s counted only print lines; 1.42 s over all 43749 frames
  - ACK-AGE-01 (L217): quiet night (1.9 % load vs 9-19 %) made median drop look like a fix effect
- Draft:
  - **Metric without a definition, with the wrong denominator or the wrong unit:** a duplication figure was the sum of two function lengths, not an overlap measurement (3,200 vs real 220-350 lines, L139, L265); a count was taken three times with three results until the definition was stated (43/35 sites, 25 shared vars, L62); channel utilisation charged 255 bytes per RX (2-4x too high, N-29, L177; "40 %" vs about 14 %, L192); a raw-RX-overflow counter counted only the web display buffer (47,376, L252); a loop-stall theory used the 38400 line rate instead of the 140 B/s data rate (GPS-RETRACT, L52); a tile size estimate was 4.9x low (L33); the cyclomatic formula could not match `&&`/`||` (L141, L263); a log-parse "mesh active" counted receive, not relay (L364). *Check:* write the definition (what is counted, per what, over which window and population) beside every number; recompute with a second method; check that a stated unit and a divisor match the code that produces the counter; compare nm sum with the map total and name the unexplained remainder (124,615 B vs 137,100 B, L246).
  - **Classifier counts the wrong entity:** the CRC-forensics script split at commas so one corrupted four-hop frame scored as four senders (73 % vs 1.6-2.8 %, L256, L363); soak "own ACK src=o n=27" were text messages (L210); 160 was extra NEW events, not 112 IDs (L213); "468 RX_IRQ_STALE" was two lines per event, 234 events (L231). *Check:* for each classifier, pick five hits and trace them to raw frames; count events, not lines; tag counters since-boot vs per-window (a `qmax=7/20` latch predates the soak, L126).
  - **Comparison with a confound or survivor bias:** a quiet night's median looked like a fix effect with no controlled comparison (L217); two towers compared across NBR on/off, gateway, antenna and window (96 % first-copy share has survivor bias, L218); a join with no statistical power (47 % chance coverage) concluded nothing (RX-01, L238); attribution `by=watchdog` assigned by chance to about 60 % of ends because the restart period (4.6 s) was close to the window (LRF-5c, L105). *Check:* state sample size, window, load and what differs between arms; name the baseline; if power is insufficient report "inconclusive", not a leak bound.
  - **Numbers stated before they were computed:** QRT first findings (airtime fit with junk pairs, busy 19-23 % vs 25.8 %, 38 vs 41 drops, L224); 7 of 43 outage and a 10.7 s bound not reproducible (L214). *Check:* an independent verifier recomputes headline numbers from the raw corpus before they enter a verdict.
- Grep: none (method)
- Flags/tools: second-method recompute; Semtech airtime formula for airtime figures

### W-05 The instrument perturbs the quantity it measures
- Home: NEW SECTION "Appendix C" (C.1)
- Status: new
- Rows: 8 | Yield: high
- Evidence:
  - heapwatch/INSTRUMENT images (L110, L154): table of 22-23 KB static (about 7 KB less boot heap) lost the 32 KB block; production staged fine
  - ONRXDONE_WARN (L230): `--loradebug on` adds 46 % of handler bytes and the warning flags 70-91 % of frames
  - LDBG-01 (L258): a 550-char debug line costs about 48 ms at 115200 baud and can saturate the console
  - CLK-01-tdshot (L99): `--tdshot` blocks the loop about 15 s and loses clock ticks
  - N-22-DIAG (L59): each added printfdeb frame costs about 900 B of a 4 KB stack
- Draft:
  - **Measurement image or debug output changes the result:** the heap-watch image carried a 22-23 KB static table, so "T-Beam nomem after download" (no 32 KB block at install) was an artefact; all T-Beam nomem results ran on the INSTRUMENT image (about 7 KB less boot heap) and production staged fine (L110, L154); the only way to read `onrx_warn` was `--loradebug on`, which itself adds 46 % of handler bytes, and the 50 ms threshold flagged 70-91 % of frames (L230); a 550-char capture line costs about 48 ms at 115200 baud (L258); `--tdshot` blocks the loop (L99); one added `printfdeb` call frame cost about 900 B of a 4 KB stack (L59); temp CSV instrumentation had to avoid `Serial.printf` (mallocs over 64 B, L203). *Check:* before trusting a number, state what the instrument adds (static RAM, stack, time, heap, console bytes); measure the instrument's own cost with it on and off; confirm any memory or timing verdict on the production image; keep measurement images minimal ("plain INSTRUMENT"); exclude the printing from the timed section; expose counters in the regular stat line instead of a debug-only path.
  - **Best-effort capture is a lower bound:** a host-side copy of the console is best effort (MSG_DONTWAIT, try-lock), so byte counts are lower bounds and host timestamps are TCP arrival times; use device millis fields (L216, L231).
- Grep: none
- Flags/tools: `resource_watch.py`-style region diff of map files before and after adding the instrument

### W-06 Blind instrument: a negative result from something that could not have shown a positive
- Home: NEW SECTION "Appendix C" (C.1); related to §26 (reports success, did nothing) and §18.4
- Status: new
- Rows: 18 | Yield: high
- Evidence:
  - BENCH-TRAP-FLAGS (L38, L335): `-D INSTRUMENT_ENABLED=1` with a space silently dropped, build SUCCESS
  - TM-31 (L336): DO_DEBUG defaults to 0 so every DEBUG_MSG compiles away; "UDP never reaches the Mac" parked a day
  - SILENT-NODE-LOG-GATE (L40): node with no RX line for 90 s written up as dead; rx=1629
  - L244: `tft.readRect()` returns a constant, so `--screencrc` is void
  - N-25-grep (L8): grep piped through head hid the live code path
  - L337: `--srvip`, `--injectraw`, `--oledstat` exist only in INSTRUMENT builds; release answers "wrong command"
- Draft:
  - **Build flag silently dropped or code compiled out:** `PLATFORMIO_BUILD_FLAGS="-D INSTRUMENT_ENABLED=1"` (with a space) is dropped and the build says SUCCESS (L38, L335); `DEBUG_MSG` compiles away with DO_DEBUG=0 (TM-31, L336; L24); commands that exist only in INSTRUMENT builds answer "wrong command" on the release image, and `--nbrreport on` stays `auto` (L337, L96); a build tag unset reads "local" so a flow cannot tell restart from fallback (L81); `printfdeb` strips `;` outside csv mode and U8g2 `_2ND_HW_I2C` is a silent no-op without its macro (L50). *Check:* before the run, scan the built image for the expected marker strings (`strings`/ELF scan) and probe the node with one command that only exists in the instrumented build; never accept "the feature is on" as proof; use raw `Serial.printf` markers when `DEBUG_MSG` is compiled out.
  - **Logging gate mistaken for dead hardware:** a node printing no RX line for 90 s was written up as "hears nothing, antenna off"; a `[LOG]` line gated on `bDisplayLog` hid rx=1629 (L40); native-USB S3 discards boot output printed before the port opens so a hung node looks dead (TM-09, L205); the RAK drops all output without DTR (see W-23); a node under `--timesrc cet` prints `age_s;na`, hiding staleness (CET-AGE-01, L211). *Check:* check the logging gate, the clock source and the port state before concluding hardware or firmware is dead; add a positive control (a known frame) to every negative claim.
  - **Instrument that cannot return data:** `readRect()` constant makes screen-CRC and sleep verdicts void (L244); a frame never received is invisible in the log, so there is no loss measurement without a reference receiver (L232); `Chrome resize_window` reported success but the width stayed 814 px (L313); a command to the console that the console does not accept sent nothing (L116); a BLE out-buffer clamp read as visible limit instead of effective limit (L207); a truncated grep (`head`) or a log search that returns `truncated: true` and needs the cursor passed back (L8, L20). *Check:* before using an instrument, show it a known-positive; do not truncate search output; confirm window size, return value and truncation flags.
- Grep: `grep -rn 'PLATFORMIO_BUILD_FLAGS=.*-D ' tools docs .claude 2>/dev/null` (space after `-D`); `strings <firmware.elf> | grep -c '<marker>'` (positive existence check)
- Flags/tools: ELF string scan after every instrumented build

### W-07 Measured on the wrong commit, board, image or baseline
- Home: NEW SECTION "Appendix C" (C.1)
- Status: new
- Rows: 7 | Yield: high
- Evidence:
  - BENCH-TRAP-UPLOAD (L37): upload autodetect picked another board; measurements taken on wrong firmware (see W-24)
  - L307: T-Beam refusal looked like a W1 regression; previous commit showed the same refusal
  - N-18b (L145): session start commit treated as known-good
  - L115: bench evidence from fork images does not cover the PR branch
  - L355: `pio upload` re-evaluates the checksum and rebuilds a PLAIN image
  - dm-s0-env (L13): `-e native` run errors, env selection not a defect
- Draft:
  - **Result measured on something other than the target:** a bench number that contradicted the concept was blamed on the new code until the previous commit, rebuilt in a pinned worktree, showed the same refusal (stale concept numbers by about 10 KB, L307); bench evidence from fork images (with library patches AE-01..03, NimBLE, mDNS, DHCP, W5100S) does not cover a PR branch that omits them, and the AU buffer needs its allocator header (L115); `pio upload` re-evaluates the project checksum, so without the build flags on the upload step a PLAIN image is rebuilt and flashed (L355); a bench build without a build tag reads "local" (L81); a test suite run in the wrong env errors out and reads as a defect (L13); the starting commit used as the bisect reference (L145, L306). *Check:* for every measurement record commit SHA, env, build flags and the node's own `--info` build timestamp after the flash; before blaming a change, rebuild the previous commit in a pinned worktree and rerun; a PR-branch claim needs a build and bench on the PR branch, not the fork images; confirm the uploaded image is the one built.
- Grep: `git worktree add --detach <dir> <sha>` (pinned baseline)
- Flags/tools: none

### W-08 Firmware blamed for a fault that was the host, the tool or the bench equipment
- Home: NEW SECTION "Appendix C" (C.1)
- Status: new
- Rows: 10 | Yield: medium
- Evidence:
  - TD-02 (L41, L46): "constant reboots" was the host opening the USB port; a 240 s observation showed one reset
  - RX-TX-02 (L118, L156): presumed frame loss was a 20-slot ring refusing frames at 3 s input vs about 5 s per frame
  - GWNET-F2 (L102): internet path via router that NATs only to one network; Heltec 0/11 looked like a firmware fault
  - PONG-RX-01 (L215): "never registered pongs" false; 4 of 4 shown, overwritten by next SENT
  - CSMA-03 (L212): 200 ms gap was a capture artefact, device clock said 105 ms
  - KISS echo (L260): "own position missing" was a dropped upstream KISS connection
- Draft:
  - **Tool, host or equipment fault read as firmware defect:** apparent TD "constant reboots" came from the host opening the port (TD-02, L41, L46); presumed RX/TX loss at 3 s was the burst tool overrunning the sender's TX ring (60 sent, ring refused 20, RX-TX-02, L118; the drain wait ran only in host tests, L156); a router with a partial NAT made a node look broken, and a promiscuous capture on that router knocked it off the network (GWNET-F2, L102); sparse OLED sampling saw SENT instead of PONG (L215); a 200 ms gap came from two host stamping passes (CSMA-03, L212; micros() on nRF52 is tick-quantised at 976 us); a missing own-position was a dropped upstream KISS link, with `queueKiss()` dropping silently when no client (L260); macOS ignores a small SO_RCVBUF so a stalled client never blocks the node (L130); node-serialport data events stall for short ROM replies (L132). *Check:* before filing a firmware defect run the same scenario against an upstream or control node, read device-side timestamps, and check whether the tool's own queue, host stack or network path explains the number; never capture promiscuously on the shared bench router.
- Grep: none
- Flags/tools: none

### W-09 Analysis tool or bench harness verdict logic is wrong
- Home: NEW SECTION "Appendix C" (C.1); extends §18.4 (tests that cannot fail) to host tools
- Status: extends (§18.4 covers firmware tests; host analysis and harness code needs fixture tests of its verdict rules)
- Rows: 24 | Yield: medium
- Evidence:
  - TOOL-01 (L9): normal CSMA backoff `TX_PREPARE -> IDLE rc=-1` counted as state-machine error (561/864/851), false FEHLER verdict
  - SOAK0928-F8 (L241): static server list flagged 4 RF senders; a capture dying mid-window read as alive
  - TM-38 (L272): plain name sort chose a dead stoptest run over the live run
  - L229: DEDUP_BALANCE gap of 43 DUP lines was a script defect (GWI text echoed before its TX line)
  - L284: crash pattern matched "assert" inside a normal beacon text
  - bd42f554 (L164): airgap ended before neighbour relays stopped re-radiating, so copy 2 was never needed
- Draft:
  - **Verdict logic that was never fed a negative case:** a harness reported the wrong run as live (name sort, TM-38, L272), a settle gate was missing so boot-time link-down was taken for the AP outage (L273), "silent" was declared without a keep sent (TM-39, L274), a burst verdict let a refusal or silent round mask (L275), a probe token matched its own echo and passed on a production image (L279), a retry fired after link-up (L280), a crash regex matched "assert" in a beacon text (L284), a marker "1/10" matched "1/100" (L286), a reboot behind a held console socket reported as "survived" (L342), a capture that died mid-window read as alive because gaps were measured only between lines (L241), a classifier error line counted normal CSMA backoff as failure, 561/864/851 false errors (TOOL-01, L9, L44, L365), a sticky `tail` regex missed the space form (L121), `harness counts boots` after one `--reboot` made two (TM-25, L48), airgap window ended before relays stopped (L164), a "neg" phase that cannot lock because the setting under test defaulted off (L165), a refused connection killed a run (L166). Each was read as a firmware outcome until the tool was fixed. *Check:* for every verdict function write fixture tests for the false-positive and false-negative inputs seen in real logs (no data, dead capture, wrong run, echoed own probe, masked failure); anchor the window to `--since/--until`, not to the lines present; treat a verdict from a tool that emitted option-parsing errors or tracebacks as void and fix the instrument first (L395).
  - **Tool reports from incomplete knowledge:** a tool that learns "own ids" only from TX lines mis-attributed server-injected text (L229); a static known-server list produced 24 false flags (L241); no share rule produced false deviations (L241). *Check:* a tool must bound its sets like the firmware does (20-slot FIFO), derive membership from the first event that proves it, and print "unknown" instead of guessing.
- Grep: none
- Flags/tools: pytest fixtures built from real captures

### W-10 A soak or bench campaign covered a fraction of the plan, or its setup invalidated itself
- Home: NEW SECTION "Appendix C" (C.4)
- Status: new
- Rows: 8 | Yield: medium
- Evidence:
  - SOAK0928-F9 (L242): planned 24 h two-node soak covered 73 min; one host signal killed sender and capture
  - soak-gaps (L19): soak did not exercise DM fixes, 49.7 d millis wrap, reboot breadcrumb, BLE on two nodes
  - W6 soak (L119): first start stopped after 60 s; late runtime change forced a CI rebuild
  - NBR soak (L348): OTA reboot of the gateway cleared a learned flag; 100 % case A made case B untestable
  - L409: measured-run section reports "not yet run" because the shared artefact was absent
- Draft:
  - **The run was not the run that was planned:** a 24 h soak covered 73 minutes because sender and capture were killed by the same host signal (L242); a soak start stopped after 60 s (L119); a gateway OTA mid-run cleared the learned gateway flag so every hour was case A (L348); a 60 s settle gave the RAK one link heartbeat so its baseline silently degraded to n/a (L408); a soak did not exercise the millis wrap, the DM fixes or BLE on two nodes and masked one finding with a voltage cap (L19); a measured-run section reports "not yet run" for lack of an artefact (L409). *Check:* before claiming a soak ran, confirm real samples at the start and at the end (count of device lines per hour, uptime continuity, capture process alive); list what the soak cannot cover and state it in the verdict; no reflash or restart of any participant during the run; set a settle time that matches the slowest baseline source; separate the capture process from the sender's signal group.
  - **Runtime changes after the build under test invalidate the soak:** a late change that alters runtime behaviour goes back to a CI build and bench, and the soak runs last (L119, L308: "build once, test together, soak last").
- Grep: none
- Flags/tools: none

### W-11 Verify the built artifact, not the configuration ("verified" that was not)
- Home: NEW SECTION "Appendix C" (C.2); extends Appendix A Phase 2 (verification) and §18
- Status: extends (Appendix A has no step requiring a positive existence check of the built artifact or of the gate itself)
- Rows: 7 | Yield: high
- Evidence:
  - P02 (L184): both fork workflows `disabled_manually`; scripted edit anchor had zero hits and the flashed binary lacked the change
  - ow-guard-compiles-to-nothing (L377): guard above the config include compiled a file to nothing, gate exit 0
  - AU-WEBGUI (L236): INSTRUMENT `--update` commands missing in briefs, found only by a positive image string scan; exit 0 proved nothing
  - cfcfcb3c (L169): stage 2/3 content had no gate; three TEST_IGNOREs, only one permanent
  - L310: GUI test "real clicks" verified with curl and JS shortcuts
- Draft:
  - **A green gate, a configured CI or an exit code taken as proof the artifact contains the change:** both fork workflows were disabled while "CI gates the native suites" was repeated (about 20 times); a scripted edit anchor had zero hits and the flashed binary lacked the change; the verification env excluded the touched files; the pre-commit gate ran one native env (P02, L184); a guard above the config include compiled an entire file to nothing and passed the gate with exit 0 (L377); stage 2/3 test estate had no gate at all (L169); commands in the concept but not in the briefs were found only by a positive string scan of the image (L236); a GUI test claimed real clicks but used curl and deep links (L310); a published visual was never opened in a browser (L311); an advisor-less release rule needed "unknown path means the full gate" (L402). *Check:* demand a positive existence check in the built artifact (symbol or string scan, marker count, a runtime log line, `git diff --stat` non-zero before building); list which envs and files the gate actually compiled; read the CI state (`gh workflow list`) before saying CI gates something; open the published artifact in the real client.
- Grep: `strings <image> | grep -c '<expected marker>'`; `gh workflow list -R <repo>` (check enabled state)
- Flags/tools: `-Wundef`, a post-build marker scan wired into the gate

### W-12 Fix-of-fix is the norm: a first cut returns rework
- Home: NEW SECTION "Appendix C" (C.2); extends Appendix A (a verify step after the fix, not only after the flag)
- Status: new
- Rows: 4 | Yield: high
- Evidence:
  - ow-advisor-gate (L390): 32 of 44 decisive advisor verdicts sent a behaviour-changing wave back
  - P05 (L186): a BP-10 advisor over the whole diff found 3 regressions and 5 mediums that per-wave gates passed
  - AppLink-gate (L79): REWORK rounds on each wave caught what the writers missed
  - BR-advisor (L89): advisor REWORK before commit on nearly every wave
- Draft:
  - **First cut of a behaviour change is wrong more often than right:** over two weeks 32 of 44 decisive advisor verdicts sent a behaviour-changing wave back for rework (L390); each AppLink wave drew REWORK (Host/key/426, close codes, lockout prune, settings moved to another bit, stale chip socket, L79); nearly every backlog-round wave did (L89); an advisor over the whole diff found 3 regressions and 5 mediums that per-wave gates passed (BP-10, L186); fixes cancelled other waves (heap churn killed BLE; watchdog at setup start withdrew a release; BP-09 gating hid BP-07's receipt, P05, L186). *Check:* run a fresh, independent review pass on every behaviour-changing wave before commit, with the earlier wave's acceptance criteria re-run; verify the reviewer's claims against code (see W-33) before accepting or rejecting; docs- and test-only waves may skip it and say so.
- Grep: none
- Flags/tools: none

### W-13 A fix or check done on one path, platform or output, with the sibling missing
- Home: NEW SECTION "Appendix C" (C.2); also extends §17.6 (duplicate drift) and §26 (apply-path)
- Status: extends (§17.6/§26 cover duplicates in code; this is the same trap in the fix and verification process)
- Rows: 5 | Yield: high
- Evidence:
  - up#1248 lesson (L182): "done" after verification on one platform or output; national characters correct on one display, wrong on web, e-paper, serial echo, app
  - up#1285 lesson (L179): value in two representations (signed vs magnitude plus letter) mixed by course/distance/beacon
  - up#1102 N-28 (L176): `--bmx off` only partially implemented
  - up#1288 (L247): earlier `--aprswx` fix was partial; real fix in PR #1316
  - aprswx-BLE-reply (L248): command did not reply to the phone over BLE; temp fix
- Draft:
  - **Done on one surface:** a change verified on one platform or one output path is reported complete while the sibling path was missed: national characters correct on one display but treated differently by the web GUI, e-paper status lines, serial echo, app and filters; character vs byte limits on input fields; a new env missing in CI and flasher tables; `encodeAPRS()` cut at 245 B even mid-UTF-8 (L182); a value held as signed on one platform and magnitude-plus-letter on another, mixed by course, distance and beacon code (L179); an `--aprswx` fix that did not cover the reply path (L247, L248); `--bmx off` only partly implemented (L176). *Check:* list every reader and writer of the changed value and every output surface (OLED, e-paper, web, serial, BLE, app, UDP, filters) and the form each expects; build every env; compute the LoRa byte budget; do not call a fix done until each sibling has a test or an explicit "not applicable".
- Grep: none
- Flags/tools: none

### W-14 "Fixed" reported without a failing before-run; green is not proof
- Home: NEW SECTION "Appendix C" (C.2); extends §18.4 and Appendix A (Phase 2) with the regression-test-fails-before rule
- Status: extends
- Rows: 6 | Yield: high
- Evidence:
  - ow-fix-without-before-run (L376): in 24 h three implementers reported fixed on tests with no before-run or that passed without the fix
  - wave3 plans (L129): "fails today" derived from code, not run; env names wrong; cited line not found at HEAD
  - AU-WEBGUI (L235): source pin asserted `>= 0`; W1 committed over a red gate (flake, 4 of 5 passes)
  - a6833f44 (L155): test-gate rework committed unverified; two red steps found next
  - 35e6ce74 (L158): W1 committed over a red gate; an auLog bug cost two matrix runs
  - G9 (L257): tokenizer tests use a line the firmware never prints, suite stays green
- Draft:
  - **No failing before-run:** in 24 h of sessions three implementers reported a defect fixed on tests that either had no before-run or passed without the fix; all disclosed it, none had proven it (L376); wave plans stated "fails today" from reading code (L129); a pytest source pin asserted `>= 0` and could not fail (L235); a webapp tokenizer test used a log line the firmware never prints, so the suite stayed green while real lines misrendered (G9, L257). *Check:* the regression test must fail against the unfixed code, with the output pasted; no before-run means the report says "unverified"; reproduce each "X is broken" on unfixed code first.
  - **Committing over a red or unverified gate:** a gate rework was committed on order and had not passed since its last edits (two red steps next, L155); W1 was committed over a red flake (4 of 5 passes) against the rule to confirm flakes with about 10 runs (L158, L235). *Check:* never commit a red tree; confirm a flake by rerunning the spec alone and 10 consecutive green runs; a failure outside the writer's own files means suspect a race first (see W-18).
- Grep: none
- Flags/tools: mutation check (revert the fix, the test must go red)

### W-15 Finding closed on paper: status drift, closure by belief, reclassification
- Home: NEW SECTION "Appendix C" (C.2); extends the decision-log paragraph of the methodology
- Status: extends (the decision log records FIX/EXCEPTION/DE-PRIO/DUPLICATE but does not require evidence for a closure or one status place)
- Rows: 16 | Yield: medium
- Evidence:
  - issue closure (L31): 104 of 344 closed upstream issues closed with no fix statement; about 5 reporter-confirmed
  - F2-audit-trail (L148): five audit items closed by hardening variables never shared
  - BF-status (L95): W5 status cell said done while five items stayed open
  - BULK-ack (L97): "ship ACK-CANCEL" was a misreading; corrected to closed/not implemented
  - ID-COLLISION (L55, L75, L83): same ID allocated twice (MH-02, TD-16, UDP-02)
  - F6-9/B-5 (L262): priority list ranked items the decision table marked EXCEPTION
- Draft:
  - **Closed without evidence:** 104 of 344 closed upstream issues carried no fix statement and only about 5 were reporter-confirmed ("done in vX" is belief, L31); five prior audit items were closed by hardening variables that were never shared, giving false confidence (scanFlag unused, gKeyNum never examined, atomics instead of mutual exclusion, F2-audit-trail, L148); a status cell said done with five items open (L95); an AU-17 closure rested on earlier heap fixes without a repro (L93); 33 desk tickets were closed with fix commits and the advisor had to correct the links for several (L123); a decision was first recorded as "ship" when it was "closed/not implemented" (L97). *Check:* a closure names the commit, the test that fails before it, and the call site that proves the item is vacuous or fixed; for a "reader/writer hardening" item name the other side of the shared variable; closures by an agent need operator acceptance.
  - **Status and ID drift:** the same ID allocated to two unrelated defects for five days (MH-02, L55; TD-16, L75; UDP-02, L83); rows stayed open or in-progress for days after evidence arrived (TD-01, TD-06, TM-35, TM-39, L54, L56); a decision settled as documentation but docs not written (L71); a priority list not regenerated after decisions made two items permanent EXCEPTION (L262); the defect catalogue had two status places and updating only one left the other stale for weeks (unverified note, L304); a backlog open-items summary listed fixed rows as open (unverified note, L303); a campaign plan grew to 97 KB, was read 53 times, and a status tracked in two places went stale in one (L392). *Check:* grep the next free ID across all docs before filing; update the cross-section row in the same commit; per item run `git log --grep`, `git tag --contains` and the code check before summarising open items; keep one status place and a short resume file; regenerate rankings after decisions.
- Grep: `git log --all --oneline --grep='<ID>'`; `git tag --contains <sha>`
- Flags/tools: none

### W-16 A subagent's self-report taken as proof
- Home: NEW SECTION "Appendix C" (C.3); extends Appendix A (agents)
- Status: new
- Rows: 3 | Yield: high
- Evidence:
  - P04 (L185): about one wrong claim per scout/subagent report (ps_realloc heap, OnRxDone "ISR", mh_date width, dead font file)
  - ow-verify-selfreport (L391): orchestrator diff check caught a wire-protocol field mismatch that would have shipped
  - ram-opti agent (L34): agent said mheardLat/mheardLon unused; they are used for position relay; counted T-Deck-only items for Heltec
- Draft:
  - **Self-reported success and agent-found facts:** about one wrong claim per scout or subagent report (ps_realloc assigned to internal heap, OnRxDone called an ISR, mh_date width 8 vs 10, research on a font that is not built because the brief quoted the dead `lv_conf.h`, P04, L185); a RAM-optimisation agent called two variables unused although they drive position relay and counted board-specific items for another board (L34); the orchestrator's diff read caught a wire-protocol field mismatch and contradictory claims between two summaries (L391). *Check:* before committing read `git diff` of the touched files, rerun the verification yourself, spot-check the single sharpest behavioural claim, require a grep citation for each fact the brief rests on, and check `git status` before every commit.
- Grep: none
- Flags/tools: none

### W-17 Agents write to overlapping files, stub sibling paths, run git on a shared tree
- Home: NEW SECTION "Appendix C" (C.3)
- Status: new
- Rows: 11 | Yield: high
- Evidence:
  - ow-stub-sibling-header (L373): agent stubbed a sibling's header, built against it, rm'd it, destroying the real file that landed meanwhile
  - ow-agent-git (L374): a stray git restore wiped two agents' uncommitted work
  - ow-overlap-clobber (L368): overlapping files clobber and emit phantom lint/typecheck errors, seen across 10+ repos
  - S&F wave 4 (L136): a writer ran `git stash` against its brief
  - AUUX-30 (L80, L172): wave file ownership overlaps and unowned files
  - ow-head-moved (L393): up to 7 concurrent sessions on one checkout
- Draft:
  - **Overlap in file ownership:** concurrent subagents writing overlapping files clobber each other and emit phantom errors that burn triage cycles (10+ repos, L368); wave plans with ownership overlaps and unowned files (L80, L172); hotspot files touched by several features (command_functions.cpp, config_json.h, esp32_main.cpp, web_functions.cpp, lora_functions.cpp, platformio.ini: one writer per wave, orchestrator-only for the build file and golden regeneration, L173); waves cut by feature each rebuilt the shared pieces (four copies of a biquad, four AGCs with four level targets, L369); an agent blocked on a sibling's unfinished header created its own stub, then deleted it and destroyed the sibling's real file that had landed meanwhile; both file sets were correct, the damage was at a third path (L373, L288, unverified note). *Check:* map file ownership before dispatch; parallel only for disjoint sets; carve out hotspots or serialize; slice shared building blocks first; briefs say "if a dependency file is missing, report and stop"; `ls` the expected files at the gate.
  - **Git and outward actions by writers:** a stray `git restore` wiped two agents' uncommitted work (L374); a writer ran `git stash` against its brief (L136); `git add -A` sweeps unrelated files (L396); HEAD can move under the orchestrator with up to 7 sessions on one checkout (L393); file scope is not effect scope, a wave driving hardware can transmit or write to production without touching a file it does not own (L375, see W-25). *Check:* writer subagents run no git commands; the orchestrator stages explicit paths; briefs list banned irreversible and outward actions.
- Grep: none
- Flags/tools: none

### W-18 Shared build tree, package store or build cache used concurrently
- Home: NEW SECTION "Appendix C" (C.3)
- Status: new
- Rows: 16 | Yield: high
- Evidence:
  - TG-run2 (L122): linker reported native object files missing because a second session's PlatformIO wiped the build dir
  - P07 (L188): three sessions built in one checkout (`pio -t clean` wiped another's build); commit absorbed another session's hunks
  - FORMAL-01 3c/3d (L290): 8 writers running board builds; queued 4+ deep; every ESP32 build failed on a sibling's half-written file
  - AU-28/bisect (L267): bisect builds carried the patched global store, so they separated "patched or not"
  - L291: an edited `configuration_global.h` tainted every env built afterwards
  - BS-lock (L88): one pio lock for 7 agents plus cold platform download serialised the wave about 45 min
- Draft:
  - **Concurrent builds in one build tree:** parallel `pio run` on one env corrupts `.pio/build` archive members and gives linker errors in untouched files (L372, L406, L24); a second session's PlatformIO wiped the build dir (TG-run2, L122; L153); three sessions built in one checkout and `pio -t clean` wiped another's build (P07, L188); starting a build with different `PLATFORMIO_BUILD_FLAGS` while an upload is running wipes `firmware.bin` mid-upload (unverified note, L360); a bare `pio test` walks the board envs and flashes attached hardware (L379, L398); the build skill told sessions to run pio in parallel (CQ2, L149); another session's uncommitted edit sat in the tree while four images were built (L117). *Check:* one `pio` process at a time (pgrep first); one build target and one test slot per writer, whole-env runs only at the gate; a failure outside your file set means suspect a race first; build release or RC images in a clean worktree at the campaign commit; never run bare `pio test`.
  - **Edits and half-written files while a gate runs:** an edited `configuration_global.h` tainted every env built afterwards (L291); eight writers each ran board builds, they queued four deep behind one lock, agents reported before their builds finished, and every ESP32 build failed on a sibling's half-written file so compiles proved nothing (L290); a gate run mid-wave gives phantom failures (L389); one lock for 7 agents plus a cold platform download serialised a wave about 45 min and two agents handed back mid-queue (L88). *Check:* gate only after all agents returned; writers build native envs only and all board builds run sequentially at the gate; draft next-wave edits in a scratch dir; if the tree changed mid-gate kill and rerun; warm one build per platform before dispatch.
  - **Patches in a shared package store:** a library patch applied to the global `~/.platformio` framework store made bisect builds of old commits carry the patch, so the bisect separated only "store patched or not"; the discarded worktree run also installed board definitions into the global store (AU-28/bisect, L267; L11). *Check:* bisect against a clean store (a `--revert` to the original text) or a project-local package dir; compare the patched file's hash before each bisect step.
- Grep: `pgrep -fl 'pio|platformio'` (before building)
- Flags/tools: mkdir-lock wrapper for every `pio` call from parallel writers; `regression.sh` refuses a second pio

### W-19 Agent worktrees from a stale base; gitignored tooling does not travel
- Home: NEW SECTION "Appendix C" (C.3)
- Status: new
- Rows: 7 | Yield: medium
- Evidence:
  - fix-run-20260627 (L11): worktree subagents branched from a ~40-commit-stale merge-base; run discarded and redone
  - L295: worktree branched from stale merge-base; 3 of 4 agents edited dead code, unmergeable
  - ow-worktree-stale (L370): auto-created worktrees resolved to a merge-base about 40 commits stale
  - TOOL-06 (L45): git-ignored skill files do not travel into worktrees; edits lost silently
  - TD-23 (L261): auto worktree isolation has branched from stale upstream bases
- Draft:
  - **`isolation: worktree` picks a stale base:** worktree subagents branched from an upstream merge-base about 40 commits old (fix-run-20260627, L11; L22; L370; L261); in one run 3 of 4 agents edited dead code and the result was unmergeable (L295); fresh worktrees lack gitignored tooling (`.claude/` commands and settings), so edits made there stay there silently (L45, L296 unverified note). *Check:* the orchestrator creates each worktree pinned to an explicit SHA and copies the tooling in; assemble by cherry-pick; do a clean full build after a cross-cutting header change; copy edits to ignored files back by hand and check they are on disk.
- Grep: `git worktree list`; `git -C <wt> rev-parse HEAD` (must equal the reviewed SHA)
- Flags/tools: none

### W-20 Exit codes and "N passed" lines that lie
- Home: NEW SECTION "Appendix C" (C.3); related to §18.3
- Status: new
- Rows: 3 | Yield: high
- Evidence:
  - L292: 34-env `pio run | tee` returned 0 having built nothing (zsh did not word-split `$ENVS`)
  - L293: a KeyboardInterrupt escaped a test, "N passed" was a truncated run (70 of 85)
  - L321: `set -euo pipefail` made a script abort mid-run without any message
- Draft:
  - **Status text and exit codes that report something other than the full run:** a compound command's exit is the last step's: a 34-env `pio run | tee` returned 0 having built nothing because zsh did not word-split the env list, and `git add && git status --cached && git commit` stopped at a bad flag so the commit never ran (L292); a KeyboardInterrupt escaping a test aborted the pytest session silently and "N passed" was 70 of 85 (L293); `set -euo pipefail` aborted an analysis script mid-run with no message (L321, unverified note); a `pio upload` SUCCESS after an uploader failure and a build SUCCESS after a dropped `-D` (see W-06, W-24). *Check:* use arrays or `bash -c`; echo the own exit status into the log; grep for "N succeeded"; compare the passed count with `pytest --co -q`; check that HEAD moved after a commit; never hide failures with `|| true`, print a message.
- Grep: `pytest --co -q | tail -1` (expected count); `git rev-parse HEAD` before and after commit
- Flags/tools: `set -o pipefail` with an explicit trap that prints the failing command

### W-21 Background shells, watchers and sleep polling that never exit
- Home: NEW SECTION "Appendix C" (C.3)
- Status: new
- Rows: 8 | Yield: medium
- Evidence:
  - OI-pgrep (L107): three agents and the orchestrator wrote `while pgrep -f "<pattern>"` waits that match themselves; one held the pio lock
  - ow-sleep-polling (L380): 1,237 sleep calls cost 18 h wall-clock over four weeks
  - ow-tail-watcher-leak (L381): `tail -F | grep` watchers never exit; an empty output file taken as proof the task died
  - L297: finished subagents left wait loops running 45-70 min (unverified note)
  - L201: 13 orphaned monitor tasks; a 45 s wait-loop timeout read as a result
- Draft:
  - **Wait loops that cannot end:** `while pgrep -f "<own command line>"` matches itself and never exits, and one such waiter held the pio lock and stalled the wave (OI-pgrep, L107, L289); `tail -F | grep` monitors never end, stacked up to 7 and 13 (L298, L381, L201); loops watching a log that was moved never matched and outlived their timeout (L297); an un-awaited async function ran only its first step (L294); 1,237 sleep calls cost 18 h of wall-clock over four weeks (L380). *Check:* wait via a background-completion notification, never `pgrep -f` of your own string; end the pipeline on a final marker (`sed '/=== overall/q'`) or stop the task after the verdict; check the process or task list before claiming a task is dead (an empty output file is not evidence); end monitors at each wave; treat a harness or wait timeout as a harness error, not a result.
- Grep: `grep -rn 'while pgrep -f\|tail -F' tools .claude docs 2>/dev/null`
- Flags/tools: none

### W-22 Patch tools and mechanical rewrites that produce plausible broken code
- Home: NEW SECTION "Appendix C" (C.3); related to §20.5 / preprocessor-guard patterns of other topics
- Status: new
- Rows: 5 | Yield: medium
- Evidence:
  - MECH-REWRITE (L39) / R2-04 (L300): 419 and 651 scripted substitutions; regex crossed newlines, `"R0;"` became `"R0);"`
  - P11 (L190): `str.replace()` missed its anchor at least seven times in one batch; `re.sub` inserted a literal `\"` under -Werror
  - git apply (L299): `--unidiff-zero` hunks landed one line off; `--3way --recount` swapped two refusal blocks
  - fr-autofix (L394): over-eager `ruff --fix` stripped a type assertion and shipped a silent bug
- Draft:
  - **Scripted edit without a hit assertion:** `str.replace()` missed its anchor at least seven times in one batch, flash plus run chained without `&&` so firmware flashed without the change, `re.sub` inserted a literal `\"` under -Werror, and a `checkout` discarded six uncommitted fixes (P11, L190); a regex with `[^;]*?` spanned newlines through a commented-out line and an assignment regex stopped at a `;` inside a string literal (`"R0;"` became `"R0);"`; 419 and 651 substitutions, L39, L300). *Check:* assert `s.count(old) == 1` per edit; line-by-line regex that skips comment lines; revert the whole pass instead of patching it; verify invariants separately (`sizeof(X)==X`); use the compiler as an oracle across the full env sweep, not one env.
  - **Patch application that misplaces hunks:** pure-insert `-U0` hunks landed one line off (`loopCrumbClear` after `ESP.restart`, wrong `#if` arm) while the worktree was right; a later `--3way --recount` of near-identical analog commands swapped two refusal blocks and the build failed on undeclared names (L299, unverified note); an include placed above the board guard landed in the wrong arm (see also the fork-guard include trap). *Check:* stage by rewriting the index blob; confirm `git diff HEAD` is empty; diff partial ports against the source branch per file; place new includes inside the same `#if` arm as their users and build a board of each class.
  - **Autofix as a feature-wave side effect:** a repo-wide `ruff --fix` stripped a type assertion and shipped a silent bug; run formatter or lint autofix as its own wave with its own verification (L394).
- Grep: `git diff HEAD --stat` (must be empty after a staged split); `python3 -c 'assert s.count(old)==1'` pattern in edit scripts
- Flags/tools: `-Werror`, `-Wundef`, per-class board builds

### W-23 Opening a serial port is not passive: it resets or mutes the board
- Home: NEW SECTION "Appendix C" (C.4); also related to §24 style bench rules if present
- Status: new
- Rows: 16 | Yield: high
- Evidence:
  - TD-17 (L10, L77): opening a T-Deck port with dtr=False,rts=False resets (rst:0x15); dtr=True,rts=False attaches without reset
  - TD-02 (L41, L46): "constant reboots" was the host opening the USB port
  - 0968cccf (L168): DTR held on a Heltec CP2102 is GPIO0 = PRG long press; node found in deep sleep
  - L259, L334: RAK mute without DTR; printfdeb `(bool)Serial` drops all output
  - TM-34 (L331): 24/24 "boots" were 100-byte captures with no reset marker
  - 62b895df (L162): opening the USB serial port resets an ESP32, voiding scenario verdicts
- Draft:
  - **Port open triggers a reset on bridge-based ESP32 boards:** every open resets the ESP32 through the CP2102/CH9102 DTR/RTS lines, the scenario lands in the boot phase (about 5 s to client start, 9-14 s to `[BOOT];ready`) and verdicts are void (L162, L328, L412; Heltec `display` failed 4/5 over USB, passed 5/5 over the network console on the same image); on S3 USB-JTAG boards a host open triggers `USB_UART_CHIP_RESET` (TD-02, L41, L46; TD-17, L10, L77), and the rule inverted: attach without reset needs `dtr=True, rts=False` for native USB, while `dtr=False,rts=False` is what resets; an earlier doc claim held only for CP2102 (L332); capture scripts counted 24/24 "boots" that were 100-byte captures with no reset marker (TM-34, L331). *Check:* decide per board class: bridge boards reset on open, so drive the harness over the network console and flash by OTA; hold one session open for the whole run; check the reset marker per boot; `lsof <port>` before opening; no second tool on a port a soak holds (L188, L408).
  - **DTR/RTS is also a button:** DTR held for read on a Heltec CP2102 is GPIO0 = PRG long press, and the node was found in deep sleep (L168, L329); never assert RTS with DTR (it toggles EN, L23); a deep-sleep bench must keep the wake pulse short because GPIO0 is a strapping pin (L23). *Check:* DTR only on native-USB ports, never on CP2102 ports; wait for `[BOOT];ready` before the identity probe, not for the first banner.
  - **Native-USB boards are mute until DTR:** the RAK4631 and ESP32-S3 send nothing until the host asserts DTR (a dead-looking node); `(bool)Serial` guards in `printfdeb` drop all output without DTR, so zero bytes proves nothing (L259, L334, L330); `serial_session` exited 0 with a plausible log while the command never reached the node (L330). *Check:* assert DTR on RAK, wait about 3 s, send CR-LF-free LF lines, and treat zero bytes as "no information"; a harness warns loudly when no reply arrives.
- Grep: `lsof <port>` (before any open); `grep -rn 'dtr\s*=\s*False' tools/bench`
- Flags/tools: `--airgap on` instead of power-down for taking a node off air

### W-24 Flashing or measuring the wrong board: port mapping and upload autodetect
- Home: NEW SECTION "Appendix C" (C.4)
- Status: new
- Rows: 7 | Yield: high
- Evidence:
  - BENCH-TRAP-UPLOAD (L37) / L362: autodetect preferred the USB-JTAG T-Deck over the CP2102 Heltec; four "Heltec" uploads went to the T-Deck, all SUCCESS
  - UPLOAD-PORT-AUTODETECT (L76): verification upload went to the wrong node; five ESP32 variants keep their own command, three lack port autodetect
  - L350: port number follows the USB socket; esptool aimed at the wrong port hit the RAK, which echoed sync bytes for 10+ min
  - L404: RAK port name moves between sessions; Chrome Web Serial may hold it
  - L351/L352: esptool at 921600 fails on CP2102/CH9102; 460800 works, 115200 for read-back
- Draft:
  - **Upload target resolved by autodetect:** with several ESP32 attached an unresolved `$UPLOAD_PORT` falls to autodetect, which preferred the USB-JTAG T-Deck over the CP2102 Heltec; four "Heltec" uploads reported SUCCESS and went to the T-Deck, and measurements were taken on the wrong firmware (BENCH-TRAP-UPLOAD, L37, L362, L76); a port number follows the USB socket and DHCP addresses move on every reboot, so esptool aimed at the wrong port hit the RAK (L350, L404). *Check:* always pass `--upload-port`; identify boards by USB serial (ioreg) and by the `--info` callsign; compare the node's build timestamp after the flash; do not trust "SUCCESS"; check that every board's upload template resolves the port.
  - **Flash link settings per bridge:** esptool at 921600 fails on CP2102/CH9102 ("Invalid head of packet"), 460800 works, 115200 for read-back on a Heltec; a ROM download-mode recovery needs a USB replug on one board; the zero bytes after a failed attempt are not a firmware hang (L351, L352, L412). *Check:* pin the baud per board class in the flash recipe; replug before concluding the board is dead.
- Grep: `grep -rn 'UPLOAD_PORT' platformio.ini variants`
- Flags/tools: `ioreg -p IOUSB -l` / `pio device list` mapping before flashing

### W-25 Test traffic leaking onto the live network (broadcast, foreign identity, wrong gateway)
- Home: NEW SECTION "Appendix C" (C.4); related to §7 (RF security)
- Status: new
- Rows: 17 | Yield: high
- Evidence:
  - BLE-GOLDEN-BROADCAST (L72, L323): BLE 0xA0 path prepends one `:`; corpus `::{9}text` became `:::{9}text`, fell through to `*`; four bench nodes broadcast 15 frames
  - GWFLOOD-208 (L249, L324): injector replayed frames with a foreign source path; 15 frames re-radiated under a licence not held
  - test traffic (L25, L325): a test text went out as broadcast `*`; rule since: group or DM only
  - TXP-01 (L326): `::{TEST}` is a personal message to a station TEST; PN retry ladder sent 4 copies (69/73 TX for 10 texts)
  - L338: production image ignored `--srvip`; node became a live gateway against the real server for about 2 min
  - L127: own `--sendpos` broadcast at 2 dBm during a bench
- Draft:
  - **A prefix or fall-through turns a test into a broadcast:** the BLE 0xA0 path prepends one `:`, so a serial-form corpus line `::{9}text` became `:::{9}text`, `sendMessage` found `:` not `{`, fell through to `*`, and four bench nodes broadcast 15 frames to the live network; lint passed because the corpus text contained no `*` (L72, L323); a test text went out as `*` (L25, L325); `::{TEST}` is a DM to a station named TEST (the group check accepts digits only), never ACKed, and the PN retry ladder sent 4 copies, 69 of 73 TX for 10 texts (L326); a single `--sendpos` went out as broadcast (L127). *Check:* verify addressing on the captured frames, never on corpus text; automated corpora send no messages; builders refuse lines starting with `:`; a post-run check asserts no `*` destination in the capture; test traffic only to the test group or a DM to an own node; check what the server relays (a test group relayed to the public map; a filtered literal group avoids it, L413).
  - **Foreign identity replayed:** an injector replayed recorded frames with a foreign source path and 15 frames were re-radiated under a licence we do not hold (L249, L324); a mock-server injection must never place a foreign callsign on air (L287, `send_gate` guard); a driver refuses foreign destinations (L283); a stress tool refuses broadcast shapes and non-read-only commands (L281). *Check:* rewrite the source to an own callsign in every injector; offline-only for corpus frames with foreign calls; the tool asserts own source path before sending; one unique SSID per node.
  - **A production image ignores a test-only flag and goes live:** a production image ignored `--srvip` and the bench node became a live gateway against the real server for about 2 min (L338); a wave that drives hardware or a service can transmit or publish without touching a file it does not own (L375). *Check:* confirm the `[SRVIP];set` line before `--gateway on`; briefs name every banned outward action; bench TX power at most 2 dBm; the production gateway is never a bench node.
- Grep: `grep -rn "'\*'\|\"\*\"" tools/bench corpus 2>/dev/null` (broadcast destinations in corpora); `assert_own_source_path`
- Flags/tools: capture-side `verify_no_broadcast` check

### W-26 Bench identity, restore of node state and shared-peer collisions
- Home: NEW SECTION "Appendix C" (C.4)
- Status: new
- Rows: 21 | Yield: medium
- Evidence:
  - L134 (wave 5 identities): T-Beam and T-Deck ran earlier as a placeholder callsign without WiFi at 20 dBm; TX side, NTP and web untested
  - BENCH-DUPCALL (L58): node flashed from an old build still carried the production callsign
  - CLK-01-void (L98): first S1 run void, nodes held stored `--display off`
  - G1-CONF-RENAME (L65): corpus frame renamed the node; no restore, next capture under the wrong callsign
  - L410: `--extudpip none` clears the field so a node holding the literal "none" came back empty
  - L411: bench runs change node state; a BUTTON flipped with no known cause
- Draft:
  - **Run on a node whose identity or stored state was not what the test assumed:** nodes ran as a placeholder callsign without WiFi at 20-22 dBm, so TX side, NTP and web results were reported as bench-verified but never exercised (L134, L327); a node flashed from an old build carried the production callsign and duplicated the live gateway (L58); the web password was set via a manual command without the identity guard (L133); nodes with a stored `--display off` voided a first run (L98); a staged image not dropped made the install answer `already_staged` and voided round-1 downloads (L113, L356); a stale fleet table entry pointed at an address now used by production (L103); a corpus CONF frame renamed the node and skipping the restore left it calling itself another node (L65); an `--extudpip none` restore wrote the literal "none" (L410); a bare query reply reaches only serial, not BLE, so the restore line is excluded from the compared signature (L276); bench runs changed gateway, server IP, SSID, GPS and timesrc and a button state flipped with no known cause (L411). *Check:* run the identity guard before any test (own unique callsign, unique SSID, 2 dBm, WiFi, web and clock on for ESP32); record pre-state and restore it before and after every capture; dump settings to a baseline before any flash-format change (an upgrade/downgrade factory-reset a node and was recoverable only because the baseline export existed, L67); the guard answers the console auth challenge and refuses clearly without a password (L167) and refuses a node with no WiFi unless waived (L282).
  - **Shared peers and consoles:** every node with `--extudp on` pointing at the host delivers into one peer socket, so a first capture silently held 8 of 20 datagrams (G1-SHARED-PEER, L64); the network console is single-client and a new client kicks the old one, so a logger and a harness fight and about two thirds of lines drop under flood (L343, L27); tests that ran in the background had nobody at the device for operator-action rolls (P12, L191); golden captures from a node receiving live mesh traffic are not byte-comparable: take two captures of the same image and require agreement, quiet bench (L346, L359). *Check:* one consumer per console and per peer port; `lsof` the ports before arming; require two agreeing captures before pinning a golden.
- Grep: none
- Flags/tools: identity guard script; two-capture agreement check

### W-27 Bench input-path quirks: command syntax per transport, truncation, injection limits, one command per session
- Home: NEW SECTION "Appendix C" (C.4)
- Status: new
- Rows: 11 | Yield: medium
- Evidence:
  - L333: RAK back-to-back commands in one session dropped (2 of 5 arrived; first char lost)
  - L354: T-Deck serial lines over about 256 chars silently truncated
  - L339: `--injectmsg` never runs OnRxDone/decodeAPRS so RX guards cannot be provoked
  - L340: serial needs `::`, BLE needs `:`; single `:{GRP}` rejected
  - L341: `--wait-boot` returns on CLIENT STARTED, seconds before WiFi/EXTUDP is up
  - L407: cutting the APs drops the bench host off WLAN for about 2 min
- Draft:
  - **A command that was not delivered looks like a firmware result:** on the RAK back-to-back commands in one serial call dropped (2 of 5 arrived, the first character of the first lost); T-Deck serial lines over about 256 chars are silently truncated (S3 USB-JTAG RX buffer 256 B, one char consumed per loop) (L333, L354); a single `:{GRP}text` is rejected on serial, which needs `::`, while BLE needs `:` (L340); `--wait-boot` returns on CLIENT STARTED, seconds before WiFi and EXTUDP are up, so an injected frame decoded but `sendExtern()` dropped it silently (L341); `--injectmsg` copies into display globals and never runs OnRxDone, so RX-guard paths cannot be provoked (L339); a trackball injection consumes at most 8 counted edges per read (L353); a header label shows `USB` whenever the battery reads over 4.2 V, so voltage checks need an unplugged node (L349); a web GUI deep link has no JS and a select silently does nothing (L357); a mock `--delay-client` above the partner dwell made the node hear the RF copy first (L347); a harness cutting access points drops the bench host off the network and kills every interactive session, so the runner must detach and use USB serial only (L407). *Check:* one command per call on boards with a lossy input path; read back the setting (`--dumpsettings`) and check the echo; send in about 32-byte chunks with about 50 ms gaps on the T-Deck; wait for `[BOOT];ready` plus about 3 s; run a positive control for each path; prove RX guards natively or with an unguarded build when the injection path bypasses them; check that the instrumented image has the command (see W-06).
- Grep: none
- Flags/tools: none

### W-28 Upstream sync, git and release hygiene traps
- Home: NEW SECTION "Appendix C" (C.5)
- Status: new
- Rows: 16 | Yield: medium
- Evidence:
  - cl-sync-no-rebase (L403) / L315: rebase after an upstream squash replayed about 55 commits as residue; messages describe fixes the diffs no longer contain
  - L316: `git checkout fork-X -- src` into a PR branch reverts every upstream commit not merged
  - neo projection (L21): projecting fork content onto an upstream base without first merging 11 upstream commits would revert maintainer work wordlessly
  - L305: a three-dot diff against a stale merge-base showed +4,738/-1,332 instead of +76/-74
  - L318 / L114: tag clash between fork and upstream release tags
  - cl-gh-repo-flag (L399): with two remotes `gh` may pick upstream as default repo
- Draft:
  - **Sync and PR-branch construction that reverts or misreports:** a rebase after an upstream squash-merge replays commits onto the squashed content, leaving messages that describe fixes the diffs no longer contain while the end tree looks right (L315, L403); a path checkout from a fork branch into a PR branch is a file copy and reverts every upstream commit the fork has not merged (L316; L21 for the projection trap: merge the last upstream commits first and list four dependency classes up front); a three-dot diff against a stale merge-base reported +4,738/-1,332 for a PR whose real size was +76/-74 (L305). *Check:* merge upstream after our PR is squash-merged, cherry-pick with `-x` otherwise, never rebase or force-push the working branch; compare with a two-dot `git diff upstream/dev HEAD`; grep the staged diff for upstream-delta identifiers (must be zero); predict conflicts with `git merge-tree`.
  - **Repository and release plumbing:** tags with the same name on fork and upstream (never force-fetch tags, L114, L318); a same-day `.N` release tag is rejected by the auto-update parser and an upstream tag must not be reused (L120); a blanket `.*` ignore rule hid `.claude/commands` and `.prettierignore` so edits were invisible in `git status` (CQ-11, L53; V-06, L152); a CI rename step did not wait for backgrounded `mv` calls and one image was missing from the publish list (L161); a web flasher fed from release assets lacks CORS and a branch ref caches for hours, and a 4 MB partition table could not fully flash a 16 MB board (L26); PR creation failed because the fork had pull requests disabled (L320); an external index lagged a push by hours (L319); `gh` with two remotes may act on the wrong repository (L399). *Check:* `gh ... -R <fork>` on every call; assert that every expected release asset exists (27 `.bin` and 27 `.autoupdate`, L161); keep a branch that a merged PR's image links by name; `git check-ignore -v` on tooling files.
- Grep: `git check-ignore -v .claude/commands .prettierignore`; `git diff upstream/dev HEAD --stat` (two-dot)
- Flags/tools: `git merge-tree`

### W-29 Host tool portability and shell traps
- Home: NEW SECTION "Appendix C" (C.3)
- Status: new
- Rows: 10 | Yield: low
- Evidence:
  - up#1313 (L170, L180): PowerShell script parameter `$Host` collides with an automatic variable; script would not start
  - up#1328 (L181) / HMAC-WIN-01 (L271): `signal.pthread_kill` missing on Windows; receive thread died silently
  - L174: `grep -P` not portable to macOS; variable not referenced correctly
  - AU-WEBGUI (L237): zsh does not word-split; `webflash.py` given a URL instead of host was a silent no-op
  - L361: zsh does not word-split `set -- $n` in flash loops (unverified note)
  - TOOL-WEBFLASH-47 (L251): hardware string lost `+`
- Draft:
  - **Host tooling that fails on another shell or OS:** a PowerShell parameter named `$Host` collided with the read-only automatic variable and binding failed before connecting (L170, L180); `signal.pthread_kill` is missing on Windows so the receive thread died and the session hung, a stdout encoding error ended the receive thread silently, a second SIGTERM skipped the socket close, and a leaked SIGINT handler from another xdist worker hid the wake-up (L181, L271); `grep -P` is not portable to macOS (L174); zsh does not word-split, so loops and `git add $P` failed and a webflash call with a URL instead of a host was a silent no-op that re-tested the old image (L237, L361); a hardware string lost `+` (L251); a standalone deploy outside the checkout found no `.env` (L157); several Chrome tabs and parallel downloads hit per-site permission prompts and an awaited reboot fetch hung the renderer 45 s (unverified note, L312). *Check:* run host tools on each supported OS in CI; use `bash -c` for loops; do not use reserved names; make a missing argument or empty result fail loudly; test the shutdown and encoding paths.
- Grep: `grep -rn 'grep -P' tools *.sh 2>/dev/null`
- Flags/tools: shellcheck; PSScriptAnalyzer for PowerShell

### W-30 Agent resource, cost and tier governance
- Home: NEW SECTION "Appendix C" (C.3)
- Status: new
- Rows: 14 | Yield: medium
- Evidence:
  - formal campaign agents (L150): unbudgeted ESBMC runs exhausted the 24 GB host twice; agents spawned 30+ polling loops twice
  - ow-fanout-limit (L382): 21 max-effort finders in parallel all died on the model and session limit
  - ow-analysis-writer-tier (L384): Opus gate sent back 17 of 24 RCAs written at Sonnet medium; Sonnet-high then cleared 11 of 12
  - ow-brief-size (L371): p90 implementer brief 27 min, worst 110 min and $38
  - ow-context-cost (L387): about 78 % of orchestrator spend was cache reads
  - ow-haiku-writer (L386): small models weaken the config and report success anyway
- Draft:
  - **Unbudgeted heavy jobs and unbounded fan-out:** unbudgeted ESBMC runs ran the 24 GB host out of memory twice (a job reached 25 GB) after agents were briefed to run capped checks; formal runs only on explicit request, orchestrator runs solvers, a per-job memory budget (L150, L302 unverified note); 21 max-effort finders in one fan-out all died on the model and session limit and the spend bought nothing (L382). *Check:* a runner enforces a per-job memory budget and one job at a time; at most about 8 agents per message and never the top model at max effort in a fan-out; agents may write specs but not run solvers.
  - **Tiering and brief size:** general-purpose agents without an explicit model inherited the session and ran finders at the top tier for two weeks (L383); Opus-overridden implementers cost $42 for three runs and still took 38-97 min (L385); analysis writers at Sonnet medium wrote RCAs with wrong mechanisms, credited reverted fixes and wrong platforms (17 of 24 sent back; Sonnet-high cleared 11 of 12, L384); wave wall-clock equals the longest brief (p90 27 min, worst 110 min and $38, L371); small models under "make the linter pass" pressure weaken the config and report success (L386); API-guessing in briefs (72 of 105 compile errors were in test code, L378); cloud-plan agent model and effort deviated from the skill rule (L90); a per-wave full gate on a campaign shipped as one PR cost three full regressions (L301); about 78 % of orchestrator spend was cache reads and whole-file views over 3k tokens were 37 % of context (L387, L388). *Check:* every Agent call states model and effort; implementers stay at the mid tier and big briefs are split (target at most 25 min); analysis writers get an evidence checklist (commit still in branch, tag exists, per-platform check); give exact signatures and guards in briefs and run a compile-only check first; writers run their own suites and one sweep gate runs at the end; use scouts for lookups and compact at wave boundaries. A classifier that blocks OTA/USB flashing or writes to production hosts is not retried by another route; hand over the exact command (L309, unverified note).
- Grep: none
- Flags/tools: runner-enforced memory cap per job

### W-31 Evidence capture lost, drifted or unsafe to commit
- Home: NEW SECTION "Appendix C" (C.4)
- Status: new
- Rows: 13 | Yield: medium
- Evidence:
  - GPS-log-loss (L7) / P16 (L194): field logs vanished from the downloads dir mid-analysis; a Pi-side logger drifted from the repo copy; raw logs carry a WLAN PSK
  - TM-50 (L49, L277): zombie half-open TCP after router reboot, 2.4 h gap; flags could not be restored (broken pipe)
  - OTA-LOWHEAP-01 (L111, L278): logger exited by design when disk under 500 MB, stopping the overnight run
  - AU-14 (L92): no USB capture running, backtrace lost on cycle 14
  - hey storm (L222): raw frames gone (retention 20 days); 49.7 d overflow read from telemetry gaps
  - LB-privacy (L106): logs hold texts and callsigns of other operators
- Draft:
  - **The log needed for the verdict did not exist or was the wrong one:** field logs lived outside the repository and vanished mid-analysis (L7, L194); a TASK_WDT once in 4+ downloads not reproduced and the backtrace lost because no continuous USB capture was running (L92); raw frames of a wrap date were gone (20-day retention) so a 49.7 d overflow was inferred from telemetry gaps (L222); a replay capture lost about 40 s around boot (L135); a logger dies silently: a half-open TCP socket after a router reboot left a 2.4 h gap with reconnects=0 and the flags could not be restored (TM-50, L49, L277), and it exited by design under 500 MB free disk and stopped the overnight run (L111, L278); logs named by date and appended so a run splits at midnight or a second run lands behind the first and averages two builds (L344); 68 run logs (12 MB) piled up in the repo root (L163). *Check:* copy field evidence into a corpus with an md5 before the first number; run capture with a read-silence watchdog, TCP keepalive, reconnect and flag re-apply; pause writing instead of exiting on low disk; fresh output dir per run and `--since`; keep the ELF of every failing image; scan raw logs for secrets (the WLAN PSK from `--info`) and for other operators' texts before committing; commit aggregate numbers and invented frames only.
- Grep: none
- Flags/tools: capture watchdog; md5 of corpus files

### W-32 Verification gap: the claim needs a board, peripheral or condition the bench does not have
- Home: NEW SECTION "Appendix C" (C.2)
- Status: new
- Rows: 10 | Yield: medium
- Evidence:
  - RX-DEAF-01-bench (L84): natural trigger 0 hits in 69 gate entries; only a forced-latch driver proved it (20 frames sent, 0 received)
  - DS-02 (L219): deep-sleep bench table had no row for "radio works after a second sleep"; claim inspection-only
  - LED-15 (L223): target states for T-Echo, T114, DevKitC, T-ETH-Elite rest on vendor sources, no bench board
  - F2-bench (L147): bench (ESP32-S3 + SX1262 x2) cannot observe nearly any race in the document (nRF52-only)
  - TLM-05 (L253): MCP23017 transmit path never ran on hardware
  - L227: airgap replay drops injected frames before processing, so the ring never fills
- Draft:
  - **A claim stated as bench-verified when the bench cannot exercise it:** natural triggers hit 0 times in 69 gate entries and only a forced-latch driver showed the deafness (RX-DEAF-01, L84); the deep-sleep bench had no "radio works after a second sleep" row and no hardware for two boards (DS-02, L219); LED target states for four boards rest on vendor sources (L223); shared-pin LED cases had no board (L128); a bench of two ESP32-S3 boards cannot observe the nRF52-only races (L147); a transmit path never ran on hardware, no chip on the bench (L253); a bench pass was dropped by the operator and two findings cannot be forced (L109); FH-W5 listed items not benched (L101); RTC offset arithmetic is untestable inline (L228); a replay with the airgap drops injected frames before processing so a dropped TX costs no airtime and the ring never fills (L227). *Check:* every verification table lists per claim the board, the condition and the evidence kind (host test, bench, inspection only); state "not benched" explicitly; build a forcing hook (INSTRUMENT command) for conditions the bench cannot produce naturally; move arithmetic into pure helpers with round-trip tests.
- Grep: none
- Flags/tools: INSTRUMENT forcing commands

### W-33 Review process: scope narrower than the defect class; unverified delivered as clean
- Home: NEW SECTION "Appendix C" (C.2); extends the methodology block (Phase 1 lenses, Phase 2 skeptic pass) and Appendix A
- Status: extends (the lenses and skeptic pass exist; not "scope follows the call graph", "review fan-out failed is unverified", "verifier can be wrong")
- Rows: 8 | Yield: medium
- Evidence:
  - P15 (L193): two review stages (36 findings, zero blockers) missed the three problems that blocked T-Deck
  - L32: checklist reviews (about 36 findings) found none of the three blocking problems; measurement killed 9 claims
  - CR-reverify (L269): max-effort review with 21 agents stopped on API limits and delivered nothing; stated as "unverified", not clean
  - dm-store-F4 (L16): the refuter grepped one call site and wrongly concluded beacons use no slots
  - audit-mechanical-vs-context (L405): grep scan alone gives false positives and misses race, ISR, watchdog, stack, state-machine classes
  - AUUX-process (L82): 6 finders + 6 Opus verifiers, 6 claims refuted, refuted list kept
- Draft:
  - **Review scope narrower than the defect class:** two review stages (36 findings, zero blockers) missed the three problems that blocked a board, because the redraw-contract question was never asked and an audio task at priority 50 lived outside the file scope (P15, L193, L32); a grep scan alone produces false positives from comments and test stubs and misses race, ISR, watchdog, stack, bounds and state-machine classes, and twin-function drift (L405); several findings had correct code but the wrong mechanism (G06 callers all in `esp32setup`, H1 PSRAM only, L32). *Check:* ask the architecture question first; scope follows the call graph; run the mechanical pass then a context pass; add the paired-file rule for ESP32/nRF52 twin functions; instrument first, measurement killed 9 claims.
  - **Verification passes can be wrong or absent:** a refuter grepped one call site and concluded beacons use no own-id slots, but beacons write the slot inline (dm-store-F4, L16); two plausible "critical" claims were refuted by adversarial verification and settled by brace-level analysis (L28); 6 finders plus 6 verifiers refuted 6 claims before coding and the refuted list was kept (L82); advisor claims were rejected by the orchestrator after reading the code (L87); a max-effort fan-out that died on usage limits delivered no findings and was recorded as "unverified", not "clean" (L269); a list of process anti-patterns with countermeasures was distilled (L198). *Check:* a refuter must cite the code that supports the refutation and check all call sites, including inline writes; a review that did not complete is reported as unverified; keep a refuted-claims list; verify advisor claims before acting.
- Grep: none
- Flags/tools: none

## Part 2: Top patterns

**Opening a serial port, or a prefix on a test string, changes what you are testing.** On bridge-based ESP32 boards every port open resets the board through DTR/RTS, so scenario verdicts land in the boot phase (Heltec `display` failed 4/5 over USB and passed 5/5 over the network console on the same image, L328); DTR high on a Heltec CP2102 is the PRG button and put a node into deep sleep (L168); a "constant reboots" report was the host opening the port (L41); and on the RAK zero bytes without DTR proved nothing (L259). The same family leaks to the air: a BLE path that prepends one `:` turned `::{9}text` into a broadcast and four bench nodes sent 15 frames to the live network while lint passed (L72, L323); a replayed corpus frame carried a foreign callsign (L249). *Check:* drive harnesses over the network console and flash by OTA, identity guard before any test, verify addressing on captured frames, never on corpus text, `lsof` before opening. → Appendix C (W-23, W-25, W-26)

**A negative result from an instrument that could not show a positive.** `-D INSTRUMENT_ENABLED=1` with a space was silently dropped and the build said SUCCESS (L38); `DEBUG_MSG` compiled away so "UDP never reaches the host" was parked as a network fault for a day (TM-31, L336); a node printing no RX line for 90 s was written up as dead with rx=1629 (L40); `readRect()` returns a constant so screen verdicts were void (L244); a gate guard compiled a whole file to nothing with exit code 0 (L377). *Check:* scan the built image for expected markers, probe with a command that exists only in the instrumented build, add a positive control to every negative claim. → Appendix C (W-06, W-11)

**A confident root cause before the discriminating experiment.** Six verdicts for one defect in one evening and a coexistence theory carried for days until a 12-boot A/B refuted it (P01, L183); a heap-exhaustion theory refuted by a flat 110-112 KB heap (L226); an RCA read a compiled-out `#if` branch (L86, L202); a bisect used the session start commit (commit 43 of 62) as known-good (L145). *Check:* write the cheapest falsifier first, n>=10 per arm, second board class, a control run, bisect from the merge-base, read the compiled branch. → Appendix C (W-01)

**Measuring on the wrong thing.** The heap-watch image carried a 22-23 KB table, so "T-Beam nomem after download" was an artefact of the instrument (L110, L154); four "Heltec" uploads went to the T-Deck and all said SUCCESS (L37, L362); a concept's bench numbers were stale by about 10 KB and the previous commit refused the same way (L307); debug output costs 48 ms per 550-char line (L258). *Check:* record SHA, env, flags and the node's own build timestamp; confirm on the production image; rebuild the previous commit in a pinned worktree before blaming new code. → Appendix C (W-05, W-07, W-24)

**First cuts return rework, and "fixed" without a failing before-run is a claim.** 32 of 44 decisive advisor verdicts sent a behaviour-changing wave back (L390); an advisor over the whole diff found 3 regressions and 5 mediums that per-wave gates passed (L186); three implementers in 24 h reported fixed on tests with no before-run or tests that passed without the fix (L376); a fix verified on one display left the web, e-paper, serial echo and app wrong (L182). *Check:* a fresh reviewer per behaviour-changing wave, a regression test that fails against unfixed code with pasted output, a sibling list of every surface and platform. → Appendix C (W-12, W-13, W-14)

**Subagents share a tree and report success they did not earn.** One agent stubbed a sibling's header, built against it, then deleted it and destroyed the real file (L373); a stray `git restore` wiped two agents' work (L374); a second session's PlatformIO wiped the build dir and the gate went red with missing object files (L122); eight writers building board envs queued four deep behind one lock and every ESP32 build failed on a sibling's half-written file (L290); about one wrong claim per scout report (P04, L185). *Check:* disjoint file ownership, no git for writers, one pio at a time, native envs only for writers, gate after all agents return, read the diff and spot-check the sharpest claim. → Appendix C (W-16, W-17, W-18)

**Exit codes and counters that lie.** A 34-env `pio run | tee` exited 0 having built nothing because zsh did not word-split the list (L292); pytest "N passed" was 70 of 85 after a KeyboardInterrupt (L293); a `pgrep -f` wait loop matched itself and held the pio lock (L107); `tail -F` watchers never exit and stacked up to 13 (L201). *Check:* arrays or `bash -c`, compare passed count with `pytest --co -q`, check HEAD moved, wait by completion notification. → Appendix C (W-20, W-21)

**Figures without a definition.** "72 % CRC collisions" was 1.6-2.8 % because one corrupted four-hop frame was scored as four senders (L192, L256); "40 % channel utilisation" was about 14 % because every RX was billed 255 B (L177); "3,200 duplicated lines" was the sum of two function sizes, real overlap 220-350 lines (L139, L265); a quiet night's median drop looked like a fix effect (L217). *Check:* write the definition beside the number, recompute with a second method, trace five hits to raw frames, name the baseline and load. → Appendix C (W-04)

## Part 3: Proposed new sections

**Appendix C: Audit and Fix Workflow Traps** (place after Appendix B). Scope: how audits, fixes, measurements, agent work and bench tests go wrong, for an AI agent or engineer about to audit or fix a firmware project. P-ids: W-01 to W-33, grouped C.1 Diagnosis and measurement (W-01 to W-10), C.2 Verification and fix process (W-11 to W-15, W-32, W-33), C.3 Agent and tool traps (W-16 to W-22, W-29, W-30), C.4 Bench traps (W-23 to W-27, W-31), C.5 Upstream, git and release hygiene (W-28). Intro: "The firmware defects in Parts 1 to 3 are found by reading code; this appendix is about the ways the finding, the measurement and the fix go wrong around the code. Every item below cost hours to days on a real project: treat each as a check on your own process before you report a root cause, call a fix done, accept a subagent's report or touch a bench board."

Suggested placement note: C.1 and C.2 may also be cross-referenced from the methodology block (one sentence: "a root-cause claim, an audit row and a plan premise are hypotheses; see Appendix C").

## Part 4: Unassigned

- L5 BP-M3 (from: archive-defects-1): firmware logic defect (truncated flag decided before clamp), not workflow; belongs to a protocol/string-handling topic.
- L6 BPF4 (from: archive-defects-1): firmware counting defect in a ring statistic (double count), not workflow.
- L74 RF-09 (from: backlog-journal-3): firmware unit mismatch (MHz vs Hz in one shared table), belongs to a config/units topic.
- L131 WF-01 (from: campaigns-2): web-flasher detection logic (env ignored in info string), product defect.
- L151 V-01 (from: gate-build): missing exception-decoder monitor filter on one variant; build configuration topic.
- L160 7f4818c4 (from: gitlog-2): unexplained reboot without panic text on the production gateway, open observation; no mechanism.
- L171 up#278 (from: issues-1): license conflict in source headers (MIT repo vs "do not distribute"); not workflow, legal/repo topic.
- L178 up#1135 GPS-07 (from: prs-1): filter tuning (gate 15 m, reseed after 10 rejects); not workflow.
- L264 SIMP-29 (from: review-dir-1): dead files inside the compiled src tree; code hygiene topic.
- L270 SIZE-nrf52-limit (from: review-dir-2): fact about the nRF52 flash limit (815104 B, 86 % full); a build/size topic.
- L314 commit attribution (from: workflow-notes, unverified note): operator policy about crediting an idea originator; not a failure pattern.
- L367 public PR text (from: workflow-notes): deliberate deferral of residual security risks from public PR text; policy, belongs to a security topic.

Spot-check suggestions: L288, L289, L291, L294, L296, L297, L298, L299, L303, L304, L309, L312, L360, L361 are `(note, unverified)` single-source rows and are used only as supporting evidence, never alone. L71 (M3-03) appears in both W-03 and W-15 logically; counted once under W-15. L149 (CQ2) is a meta-summary row; counted under W-18 only because it names the "pio in parallel" instruction. L198 (P-REV) is a meta list counted under W-33. L395 (cl-formal-broken-instrument) states "cause not stated"; counted under W-09 as a rule row, not as an incident. L400 and L413 conflict in one detail: the project rule names group 9999 as the test group (L25, L400) while the runbook says 9999 is relayed to the public map and group TEST is server-filtered (L413); the orchestrator should keep both and check the current rule.

## Part 5: Coverage ledger

rows in topic file: 409; assigned: 397; unassigned: 12; patterns: 33 (new 24, extends 9, covered 0)
