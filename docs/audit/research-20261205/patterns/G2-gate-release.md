# G2 Gate and release process: pattern draft

Source: `/tmp/audit-research/w2/G2-gate-release.rows.md` (212 primary rows, cited by row id; where an id is shared by several rows the gatherer is named) plus the pattern notes in `notes-all.md`. Patterns G2-28 to G2-30 are classics with no MeshCom row (marked). Where a pattern cites a notes-only id, it is marked "(notes)".

## Part 1: Patterns

### G2-01 Gate passes on a broken instrument
- Home: NEW SECTION "Verification Gates and Release Process" (place after §18)
- Status: extends §18.4 (§18.4 covers tests that cannot fail, not the gate runner, parsers and tool wrappers around them)
- Rows: 12 | Yield: high
- Evidence:
  - neo 8-env gate: 40/40 green, region check did nothing, tested the string "error" not the exit code
  - OTA-LOWHEAP-01 CI budget: header regex saw 5 of 33 envs (5 of 36 in the tools-tests row)
  - R3-11-HEXSCAN: strings on Intel HEX returns 0 for every needle, looks like a clean pass
  - verify_captures (campaigns-2): passed on zero captures
  - b94c0166: ruff gate `--select` on the command line overrode ruff.toml
  - mock-suite-pipe: `| tail -3` replaced the suite's exit status
- Draft:
  - **A gate verdict from an instrument that never saw the target:** a gate step that is absent, projected out of the tree, fed the wrong input, or whose exit status is lost reports green. Forms seen: the check tool not present in the tested tree and "No such file" counted as pass; the step tested for the string "error" instead of the exit code (neo 8-env gate); a pipe (`| tail`) that returns the last command's status (mock-suite-pipe); a header regex that matched 5 of 33 CI envs (OTA-LOWHEAP-01 CI budget, OTA-LOWHEAP-01 tools-tests); a string scan over an encoding that cannot contain the needle, such as ASCII-hex `.hex` (R3-11-HEXSCAN); zero captures, zero cases or a missing env counted as pass (verify_captures, TG-unity-zero); a runner that guessed case counts from the log and hid a unittest exit status (REG-08); a command-line option that overrides the config file the project thinks it enforces (b94c0166: `ruff --select` vs `ruff.toml`); an out-of-memory job or a missing tool read as pass or as a failed model (run_cbmc table, tool setup rows: exit 127 reported as model failure); a harness that read a payload word as a crash ("assert" inside "Wasserturm", RG-harness). *Check:* for every gate step, (1) remove the target or feed it the known-bad input and confirm the gate goes red (a red-before test, e.g. test_gate_reads_real_ci_header_format); (2) assert a lower bound on the count of things examined (envs, cases, captures, regions), and fail on zero; (3) read exit codes, never output text, and never pipe a gating command (`set -o pipefail` or no pipe); (4) a tool that errors (missing binary, OOM, exit 127) is a tool error, not a verdict either way; (5) the gate prints the counts it derived from structured output, not guessed ones; (6) run the check tool against a real log or artifact of the production pipeline, not only a fixture.
- Grep: `\|\s*tail|\|\s*head|\|\s*grep` in gate scripts (pipe after a gating command)
  `grep -n 'if.*"error"\|grep -q.*error' tools/*.sh` (text test instead of exit code)
  `--select|--ignore` on a lint command line when a config file exists
- Flags/tools: `set -o pipefail`; ruff pinned with the config file as single rule source; mutation self-test per lint (golden-selftest)

### G2-02 A check that cannot see the field, the window or the stale state it is meant to catch
- Home: NEW SECTION "Verification Gates and Release Process" (place after §18)
- Status: extends §18.4
- Rows: 6 | Yield: medium
- Evidence:
  - TD-keylock-vault: byte-identical backup check compared an export that omits the NVS-only field
  - BAT-03-miss: bench read taken before 10 plausible samples could flip it back
  - AU-28 (tools-tests): patched store with only a marker was skipped as already patched
  - gw_net_matrix: window started before the srv line; "in use" reported the path not the network
  - DRIFT-LINT-PHASE: cell can only resolve to a test dir, so bench-only rows never fill
  - pages_flasher marker check: truncated image passed
- Draft:
  - **Observation point or oracle structurally blind to the defect:** the check reads a projection that drops the changed thing (a config export without the NVS-only key, TD-keylock-vault), samples at a moment before the regression can show (BAT-03-miss), anchors its window on the wrong log line (gw_net_matrix), accepts a marker as proof of the whole block (AU-28 store check, pages_flasher truncated image), or can never be satisfied by the kind of evidence the row needs (DRIFT-LINT-PHASE). *Check:* for each check, name the defect it is supposed to catch, then produce one input where the defect is present and see the check fail; compare against the full state (hash of the whole block, the whole image, all persisted keys), and take bench readings after the settling time of the mechanism (replay a recorded series in a host test).
- Grep: none

### G2-03 Gate steps that skip silently, and skips not shown in the summary
- Home: NEW SECTION "Verification Gates and Release Process" (place after §18)
- Status: extends §18.4 (§18.4 lists unconditional skip/xfail in single tests, not skips in the runner or by environment)
- Rows: 3 | Yield: high
- Evidence:
  - TG-hardlist: page tests and tool self-tests named one by one, a new file is silently not run
  - TG-ignore: TEST_IGNORE when four raw logs are not local; depends on a machine's Downloads dir
  - TG-formal: missing formal tools give SKIP not FAIL, default gate says nothing about them
  - P09 (cited from G2-04): "381 cases green" hid three TEST_IGNORE pins
- Draft:
  - **Skip is a pass-like result:** hard-coded step lists (TG-hardlist), tests that ignore themselves when a local corpus is missing (TG-ignore), opt-in heavy checks that report SKIP when the tool is absent (TG-formal), and summaries that print "381 green" without the IGNORED count (P09). *Check:* the runner discovers suites by pattern and fails if a test file exists that no step runs; the summary prints passed, failed, skipped and ignored per step, and the skipped count must not grow between runs (T-03); an input that is missing becomes a recorded SKIP that the release checklist must name, or a fetch step, never silent. State in the report which opt-in checks did not run.
- Grep: `TEST_IGNORE|pytest\.skip|SKIP` in test and gate sources; hand-kept lists such as `SELF_TEST_TOOLS`

### G2-04 Gate narrower than the release
- Home: NEW SECTION "Verification Gates and Release Process" (place after §18)
- Status: extends §18.4 (CI that does not build PRs) and §18.3
- Rows: 9 | Yield: high
- Evidence:
  - TG-boards: gate linked three nRF52 boards, ESP32 breakage found only at tag build
  - gate coverage (campaigns-2): 407 of 644 src files in no native env
  - P09: wave gates built 5-8 envs, release failed 5 of 32
  - T-03: #1114 green on 7 default envs, failed the linker of four others
  - up RadioLib pins (workflow-notes, note, unverified): two envs pin an older library
  - classic ESP32 IRAM sameness: "nine envs identical" is a snapshot
- Draft:
  - **Gate breadth must equal release breadth:** boards that ship but are never built in the gate (TG-boards, P09, T-03), source files compiled in no host env so 407 of 644 files have no test (gate coverage), envs with a different pinned library version that only they break (RadioLib 7.1.2 on t_deck_pro and t5_epaper, a note), a "these envs are identical" argument that is a snapshot and breaks when one board `#ifdef` adds an ISR (classic ESP32 IRAM sameness), a whole file class with no lint (CQ-09: Python tools, 104 findings on one harness), and a 11.6-minute gate that ran everything every time (TESTGATE-01). *Check:* compare the list of released envs (`grep -c '^\[env:'`, the CI asset list) with the envs the gate builds; every gap is either closed or listed in the gate output as "not built". Add a trigger, not an argument, for each sameness claim (a diff of `IRAM_ATTR`/ISR under board guards). Group envs by pinned dependency and build one per group when shared code changes. A new check class (lint, scanner) gets a gate step, not only a script.
- Grep: `grep -c '^\[env:' platformio.ini variants/*/platformio.ini` against the gate's env list
- Flags/tools: `pio project config --json-output`; coverage of `src/` by host envs (`tools/coverage_native.sh`)

### G2-05 Change-based test selector misses the readers of the changed files
- Home: NEW SECTION "Verification Gates and Release Process" (place after §18)
- Status: new
- Rows: 13 | Yield: high
- Evidence:
  - BULK-A0-gate: `--changed` missed four pytest files that read `src/`
  - TG-sel2: after the shared reader header, 26 suites dropped out of selection
  - TESTGATE-01 (tools-tests, include closure): hand-built closure can miss a header the compiler reads
  - TG-sel1 and 944639a1: a `-f` filter replaced every env's test_filter, ten false failures
  - TG-sel5: flag parser fault made the selector's own closure test check nothing
  - TG-sel4: unknown changed path must select the full gate
- Draft:
  - **A selector that decides what to run drops steps silently:** the rule list is hand-kept (PYTEST_FIRMWARE, FILE_READ_RE), so a new reader, a refactor to a shared reader header (26 suites dropped, inventory 48 to 22; TG-sel2, ab8c0b30), or a pytest file that reads `src/` is skipped (BULK-A0-gate, TG-sel3, 5662c69f). Include closure built by hand misses what the compiler sees (TESTGATE-01 closure row). A command-line filter replaced per-env filters and crossed suites with envs (TG-sel1, 944639a1). A dirty tree selects more than the wave, because other sessions' files count (change-based run row). *Check:* unknown path means full gate; a self-test requires every src-reading test file to be registered; compare the closure to `c++ -MM`; a broken lookup must not pass as "no gap"; the selector's own tests must be proven able to fail (TG-sel5). Full gate stays mandatory before release, before an upstream PR, after sync, at campaign end.
- Grep: `FILE_READ_RE|PYTEST_FIRMWARE` in the selector; `grep -rn 'repo_slurp\|repo_fopen\|fopen(' test/`

### G2-06 RAM or size gate reads the summary line instead of the tight region
- Home: NEW SECTION "Verification Gates and Release Process" (place after §18); cross-ref §2 (memory)
- Status: new
- Rows: 7 | Yield: high
- Evidence:
  - PlatformIO RAM summary: `ttgo_tbeam` RAM 7.9 % while IRAM 96.2 %
  - MEM-03: guard checked dram0_0_seg only; build at 99.98 % of iram0_0_seg passed; upstream CI failed by 104 B IRAM and 304 B DRAM
  - 06b3a6db: RAM summary hid S3 static growth of 20-25 KB
  - OTA-LOWHEAP-01 (tools-tests, RAM summary): missing region baseline or missing map must fail
  - SIZE-safeboot: flash limit shown is the 3.4 MB app limit, real factory partition 720896 B
  - ow-shared-build-numbers: nRF52 RAM line always about 99 %
- Draft:
  - **Aggregate memory number in place of the binding region:** the build summary measures against a total that includes PSRAM or the wrong partition, so a board with 20 B of IRAM left reads 7.9 % (PlatformIO RAM summary, MEM-04-meas), safeboot shows the app limit not the 720896 B factory partition (SIZE-safeboot), the nRF52 RAM line counts the heap reservation (ow-shared-build-numbers). A guard that reads one region (dram0 only, MEM-03) misses the other; one number where the consumer needs two (IRAM and DRAM; largest block and total) passes a build that does not link or that starves the heap (06b3a6db, S3 +20-25 KB static). *Check:* gate per env on every linker region from the map file against a stored baseline with a headroom threshold; fail on missing baseline, missing map or unknown region; read size from a clean sequential build, not a shared incremental one; print per-region headroom in the summary; state the real limit per env (safeboot partition, flash size).
- Grep: `grep -n 'RAM:\|Flash:' tools/*.sh .github/workflows/*.yml`; `iram0_0_seg|dram0_0_seg` in the gate tool
- Flags/tools: `-Wl,-Map`, `tools/resource_watch.py` style region parser, `size -A`

### G2-07 Review scope and env coverage too narrow
- Home: NEW SECTION "Verification Gates and Release Process" (place after §18)
- Status: new
- Rows: 4 | Yield: high
- Evidence:
  - MEM-03-REVIEWGAP: review built four envs, two of them the just-relieved boards
  - PR1114-REVERT: merged then reverted same day; build table lacked the tightest three envs
  - L-08: "23 of about 37 envs" reported green with one env open
  - U-02: build before writing on boards the author lacks; state what was not built
- Draft:
  - **A review that says "builds green" for the envs it chose:** the four envs built were the easy ones, the three tightest (ttgo_tbeam 20 B IRAM, E22_XML-DevKitC 920 B DRAM) were not (PR1114-REVERT, MEM-03-REVIEWGAP); a partial count reported as green (L-08); background builds with no per-env summary. *Check:* the review states built, failed and total as numbers from the run, compared with `grep -c '^\[env:'`; the build set must include the tightest memory env per chip family and one env per build filter; whatever was not built is named; reviewing only one directory (src/t-deck) misses shared files (TD-AUDIO-PRIO, notes).
- Grep: none

### G2-08 CI absent or disabled: the gate holds by discipline alone
- Home: §18.4 (extends: "CI that runs no tests and doesn't build PRs")
- Status: extends (the checklist notes the missing PR build; the rows add the claim and the disabled workflow forms)
- Rows: 4 | Yield: high
- Evidence:
  - TG-noserver: CI builds on tags only, runs no test, no PR/push build
  - F6-6 / F1-B07: tags only; scanner cannot fail; fixes verified only by author
  - tdeck-CI: both fork workflows disabled_manually; "CI gates every PR" claim false; bare gh resolves to upstream
  - REG-07: CI ran only two native envs, workflows disabled
- Draft:
  - **CI claim not equal to CI state:** the workflow triggers only on tags (TG-noserver, F6-6), the workflows are manually disabled (tdeck-CI, REG-07), the documented "CI gates every PR" is false, and the CLI picks another repo (bare `gh` resolving to upstream). Merging then relies on discipline; upstream merged PRs within minutes and reverted them (see G2-14). *Check:* read the workflow triggers and the repository's enabled state (`gh workflow list -R <repo>`), not the docs; if the gate is local by decision, record that and require the gate output in the PR; check that branch protection requires the checks it relies on (see G2-28).
- Grep: `grep -n '^on:' -A6 .github/workflows/*.yml`; `gh workflow list -R <owner/repo>`

### G2-09 Baselines and goldens that go stale, or that cannot fail
- Home: §18.4 (extends: golden and baseline files)
- Status: extends
- Rows: 10 | Yield: high
- Evidence:
  - GOLDEN-MACROS-01: stale golden, 900+ lines differ, no gate checks it
  - 84eed6d5: baseline not regenerated for about two months; stale again after ca8da6f3
  - 662f2d07: generated live entry went stale after line markers shifted, recurrence of 5662c69f
  - FORMAL-02: committed live copy of the request path checks old code
  - GOLDEN-LAYERS: vectors from current output are "oracle: current-behaviour", find no old faults
  - GW-SRV: forced-naming scheme, an unnamed diff fails
- Draft:
  - **Golden or baseline that no gate re-checks, or that records current behaviour as truth:** a stale golden with no gate (GOLDEN-MACROS-01, 84eed6d5), a generated copy of production code that is not regenerated after an edit (FORMAL-02, 662f2d07), a build-config golden that goes stale when upstream edits a variant ini (sync-golden-regenerate), a key audit that catches a new key only because someone wrote it (ext-reg), goldens produced from current output that cannot find old faults (GOLDEN-LAYERS). *Check:* every baseline has a regenerate command and a gate step that compares or regenerates in memory (`--check`); regenerate, never hand-edit; an expected change must be named (EXPECTED_DELTAS: unnamed diff, stale rule or wrong stated value fails; GW-SRV); each lint carries a mutation self-test (delete one `putInt()` and the lint must fail; golden-selftest); compare resolved config, not only macro dumps (variant-ini-effective: `pio project config --json-output`, 68 envs). A baseline that is empty or absent must fail, not pass.
- Grep: none
- Flags/tools: `pio project config --json-output`; `APRS_GOLDEN_UPDATE`-style opt-in update switches (never set on the side)

### G2-10 Verification run on a different tree than the one that ships
- Home: NEW SECTION "Verification Gates and Release Process" (place after §18)
- Status: new
- Rows: 7 | Yield: high
- Evidence:
  - SOAK-UNBUILT-COMMIT: final tree committed with no board build after the gate ran on an earlier tree
  - a6833f44: committed unverified, compile error and flag bug found only at next gate
  - P14: three releases verified per change, not on the final tree; pre-fix safeboot shipped
  - L-07: gate ran on a scratch copy; release committed with "gate of the previous day"
  - E-04: run checks on the committed tree after the last edit
  - neo commit cut: per-path chapter commits not compilable alone
- Draft:
  - **Green on an earlier or different tree:** late edits after the gate (SOAK-UNBUILT-COMMIT, L-07, E-04), blind edits in several waves without a run (a6833f44), a release commit with a web change newer than the bench images (WEB-WX-01 desk commit 35ae3418), per-path commits that cannot compile alone because a type change crosses chapters (neo commit cut), a gate on a scratch copy, "reuse gate build" that failed freshness (P14). *Check:* record the commit hash the gate ran on and compare it with the release commit; re-run the gate after the last edit or prove no host file changed; build every commit of a split series; flash the tagged commit, count the images; state what is host-tested only.
- Grep: none

### G2-11 Paths shipped without hardware proof, and gaps not stated
- Home: NEW SECTION "Verification Gates and Release Process" (place after §18)
- Status: new
- Rows: 11 | Yield: medium
- Evidence:
  - W4 --update forget: only 1 of 3 nodes answered, so a cleared stage is not proven
  - AU-23 not proven: run may not have hit split heap
  - wave 3 bench gaps: ten items not benchable
  - WX-01 verification: no LTR390 or anemometer on bench; field test necessary
  - T-05: "code+QA only" for a path that transmits after update is a blocker
  - RG-w6: raw log mixed three runs, soak not free of web use
- Draft:
  - **Claim stronger than the evidence:** proof taken from one node of three (W4), a run that may not have reached the condition (AU-23), sensors absent from the bench (WX-01), a soak whose log mixes runs and whose window was disturbed by a web request that moved heap about 1 KB (RG-w6), a bench script that treats "flashed, build unverified" as success, hardware-dependent paths with no bench part (wave 3, wave 4 lists). *Check:* each report carries "not run / not proven" with the reason; proof names board, env, build string (`--info`), capture length (at least 4 minutes), and reboot detection by uptime counter, not by a banner; soak tables list window, build and metrics against the prior run and a "what this does not prove" line; a path that transmits after update needs a field test.
- Grep: none

### G2-12 Memory gate skipped or waived for a release
- Home: NEW SECTION "Verification Gates and Release Process" (place after §18)
- Status: new
- Rows: 5 | Yield: high
- Evidence:
  - HEAP-GATE-WAIVED: gate skipped or waived for six releases (node unreachable, operator, not in LAN)
  - HEAP-GATE-SKIP-1030: T-Beam unreachable, static +672 B only estimated
  - L-14: release with skipped idle-heap gate; scripts counted "flashed, build unverified" as success
  - rel-heap-baseline: default 60 s boot timeout yields no heap line (exit 2); needs 400 s
  - T-09: idle heap vs baseline, more than 3072 B below FAIL
- Draft:
  - **The one dynamic memory gate is the first to be skipped:** the idle-heap gate needs a particular board on the LAN and a login, so releases shipped with it waived for six consecutive tags (HEAP-GATE-WAIVED, HEAP-GATE-SKIP-1030, L-14), replaced by a static delta "reasoned" instead of measured. A harness with a too-short boot timeout fails with no reading (rel-heap-baseline). *Check:* an unmeasured gate is FAIL for the release, or a named waiver is written into the release text; "unverified" counts as failure in test scripts; the gate reads release images only (instrument builds sit about 3.5 KB lower); keep a second reachable board or a recorded baseline per RAM class.
- Grep: none

### G2-13 Description, comment or notes that disagree with the diff
- Home: NEW SECTION "Verification Gates and Release Process" (place after §18); cross-ref the Methodology note on safety-claiming comments
- Status: extends (the methodology treats safety comments as hypotheses; rows add PR descriptions, env counts and "fork-only fixes" labels)
- Rows: 5 | Yield: medium
- Evidence:
  - 12e35ad0: port commit described eight files as fork-only fixes; measured against v4.40a they were comments, log gating, a marker and HTML drift
  - H-15: comment rewritten to make a bit look free (PR #1227 charge_led_mode.h)
  - S-08: #1118 "four variants" in text, two in diff; #1175 "30 s minimum interval" did not exist
  - S-05: PR body cited 12 envs absent from its platformio.ini
  - L-12: comment "aprsmsg bleibt unveraendert" was wrong, encodeAPRS overwrites msg_len and msg_fcs
- Draft:
  - **Prose claim not reconciled with the diff:** PR text lists variants or intervals the diff does not contain (S-08), env counts not copied from the gate run (S-05), a commit message names fixes that are comments (12e35ad0), a comment is rewritten to make a flag look free (H-15, #1227), a comment claims a field stays unchanged while the callee overwrites it (L-12). *Check:* diff the description against the diff (number of files, variants, constants); copy env counts and test counts from the run just made; treat a rewritten comment as a blocker until the code is shown to enforce the claim.
- Grep: none

### G2-14 Upstream porting and sync traps
- Home: NEW SECTION "Verification Gates and Release Process" (place after §18)
- Status: new
- Rows: 15 | Yield: high
- Evidence:
  - pr-checkout-reverts-upstream: `git checkout fork-dev -- file` silently reverts upstream changes
  - S-04: same, grep staged diff for identifiers of the upstream delta
  - #1115 (workflow-notes): path filter drags five fork couplings; removing src/safeboot breaks the link
  - P08: upstream reverted three PRs, two hunks merged without conflict markers; rebase after squash
  - S-07: PR opened on a base the maintainer changed in the same minute
  - U-01: first upstream comment within the day; #1219 merged in 4.6 h, revert 4 min after review
- Draft:
  - **A port, sync or PR cut that carries or loses more than intended:** copying whole files instead of merging reverts every upstream change not yet merged (pr-checkout-reverts-upstream, S-04); a path filter carries fork-only couplings (native envs, extra_scripts, -Werror policy, `--port`, NATIVE_BUILD blocks; #1115, pr-fork-couplings, S-03) or removes a define the safeboot link needs; a merge from dev loses hunks without conflict markers (P08, S-07: three variants hunks); `git cherry`/`apply --check` misreport fork ports (sync-fork-ports-misreported); an ack hook placed behind a function that ages out, or an include landing inside a feature guard (DM-PORT-PITFALLS). Maintainers merge in seconds and revert whole PRs (U-01, UPSTREAM-LESSONS), so a PR with three topics loses all three (S-01), a multi-commit PR is hard to revert (S-06). *Check:* after each checkout run `git diff --cached upstream/dev -- <file>`; the count of reverted upstream lines must be zero; fetch immediately before opening the PR; grep the staged diff for fork couplings; build the smallest board env without the feature; one topic per PR and one commit; no binaries unless the PR is the release (S-09); branch from upstream/dev.
- Grep: `git diff --cached upstream/dev -- <file>`; `git merge-tree` before merging

### G2-15 Project PR standard (R1-R4) and definition of done
- Home: NEW SECTION "Verification Gates and Release Process" (place after §18)
- Status: new
- Rows: 8 | Yield: high
- Evidence:
  - R1: fix works on the author's board while the same logic lives elsewhere
  - R2 / R2-newenv: change breaks a platform nobody built; new env unknown to CI ships no board
  - R3: national characters fixed on one display, web UI, e-paper, serial, app each handle the bytes differently
  - R4: LoRa 255 B frame budget; PR needs byte calculation for longest input on longest path
  - T-01: definition of done per fix: red-before/green-after test, gate green, every env builds
- Draft:
  - **The four review rules, each from an incident:** *R1 complete across platforms:* list every site that implements the logic (ESP32 classic/S3, nRF52, display families) as changed or not affected; a fix on one board while the sibling keeps the bug. *R2 every env builds:* quote the build command and the envs built and failed; a new env is also asset name, `.autoupdate` twin (application images only) and a bootloader built for its flash size (shared bootloader with wrong flash header stops the app at boot), checked against CI globs and counts (R2-newenv); run a native test if the PR touches a unit (R2-native), never bare `pio test`. *R3 checked against every surface and sanitizer:* a text, setting or command change reaches display, web UI, e-paper, serial echo, app and external sanitizers, each treating the bytes differently. *R4 LoRa byte budget:* byte calculation for the longest input on the longest path and where the limit is enforced (255 B frame; 105-byte reply budget). Definition of done: failure demonstrated, red-before/green-after test, host gate green on the final tree, every affected env builds, RAM/flash delta, finding id in the commit (T-01, T-02). *Check:* apply R1-R4 as four questions to every PR; reject a PR that answers none.
- Grep: none

### G2-16 Audit method, tooling and verdict hygiene
- Home: Methodology block (top of the file) and Appendix A (extends)
- Status: extends (adds: scanners rank, never gate; verification and closing rules)
- Rows: 10 | Yield: medium
- Evidence:
  - V-01..V-08: every agent finding grepped once; no closing by the implementer (16 of 19 "fixed" held)
  - U-03..U-11: one comment per round, cite history with hash, numbers not adjectives
  - CQ-12: no full audit since 2026-07-12 despite about 125 fix commits; 778 scanner hits never triaged
  - TOOL-SCAN / TOOL-DUP / TOOL-METRICS: scanners scan whole files, rank only, no pass/fail
  - SEVERITY-MAP: a finding without file:line, mechanism, evidence is a guess
- Draft:
  - **Audit process rules that kept verdicts honest:** two modes (full and PR-delta where only new findings block), independent lenses then a skeptic pass with CONFIRMED/PLAUSIBLE/REFUTED, a decision log (AUDIT-METHOD); verdict lists header scope, method and not-covered, cites file and function (lines drift within hours), severity after refutation, and mandatory tables for corrections and refuted claims (V-01..V-08); every agent finding is grepped once because finders are right on the line and wrong on mechanism (setup vs loop, PSRAM vs internal heap); the implementer never closes own items (self-adjudication); a finding without file:line, mechanism and evidence is a guess (SEVERITY-MAP). Scanners (TOOL-SCAN, TOOL-DUP, TOOL-METRICS) scan whole files and give ranking signals with no threshold, so use them with line filtering on a PR; an untriaged scanner backlog (CQ-12: 778 hits, 4 CRITICAL sprintf) after many fix commits is itself a finding. *Check:* re-audit after a bounded number of fix commits; run the verify pass on every flagged item; record numbers from this run only.
- Grep: none

### G2-17 Fix whose premise was never measured; fix-of-fix chains; items closed on paper
- Home: Methodology block and Appendix A (extends the decision-log rule: treat each row as a hypothesis)
- Status: extends
- Rows: 3 | Yield: high
- Evidence:
  - F6-1 / Nr 59: mandated CRITICAL fix (11 `while(true);` on radio-init failure) dropped; report excluded the file as "not built by either mandated target" and marked A2 done
  - RM-GWRELAY: remote-management gate keyed on `msg_server`, which a gateway also sets on RF-relayed frames; nodes behind a gateway dropped every command
  - AU-28/CI: CI patches a fresh store with the v1 block, a release from HEAD would break AU for every user
  - notes: 9696a3ba AE-01 failed HTTP header lines >= 2048 B while GitHub's 302 carries 4204 B, AU downloads failed for about a day (notes); 5b1e1da8 -> ace935c6 -> e34ca88b liveness probe chain (notes); N-13/N-14/F2-6 atomics on variables nobody reads (notes)
- Draft:
  - **A hardening or audit fix that rests on an unmeasured premise:** the premise is an assumed property of the traffic, the toolchain or the board set. RM-GWRELAY keyed on a server flag that gateways also set; AE-01 formal hardening assumed header lines under 2048 B (notes); AU-28 assumed the CI store carried the right block (AU-28/CI). An audit row is closed "on paper": the file is excluded as not built although it is in `default_envs` and CI-published (F6-1), or a variable was hardened that no reader uses (notes N-13, F2-6). Chains of fixes follow (notes: liveness probe, gateway cancel), each fixing what the previous missed. *Check:* treat each audit row and each hardening as a hypothesis: capture real traffic, headers or the artifact before and after (a before-run); the closing evidence names the call site that reads the fixed variable; re-derive "not built" from `default_envs` and the CI asset list, not from the fix report; run the changed path against the production peer (GitHub redirect, gateway-relayed frame) before shipping.
- Grep: `while\s*\(\s*(true|1)\s*\)\s*;` (dead-stop loops), `grep -n 'default_envs' platformio.ini`

### G2-18 Release notes: body size limit, and notes that omit shipped commits
- Home: NEW SECTION "Verification Gates and Release Process" (place after §18)
- Status: new
- Rows: 5 | Yield: medium
- Evidence:
  - RELNOTES-SIZE-01 (archive-defects-2): release notes over 125,000 characters failed the first CI run; tag moved twice
  - c4d61860: CI built every env then failed at release step (135,916 bytes)
  - a57fa00e: release body 129,901 characters refused; first tag deleted
  - RELNOTES-SIZE-01 (backlog-2): closed as won't-implement, history moved to archive
  - rel-notes-completeness: notes can silently omit shipped commits
- Draft:
  - **Publish step fails or lies at the end of a 20-minute build:** the platform refuses a release body above 125,000 characters, hit three times (RELNOTES-SIZE-01, c4d61860, a57fa00e), after every env was built, and the "size check in gate planned" was later closed as won't-implement. Notes drift from the commit: shipped changes not listed, remembered test counts stale (rel-notes-completeness). *Check:* gate on the byte length of the notes file before tagging; require that every commit in `prev-tag..HEAD -- src variants platformio.ini` appears in the notes; copy counts from the run just made.
- Grep: `wc -c release-notes.md` (limit 125000)

### G2-19 Version tag the updater cannot parse
- Home: §10 OTA Update Security (extends: update discovery and version compare; add 10.4 "Update discovery and version tags")
- Status: new
- Rows: 8 | Yield: high
- Evidence:
  - cl-tag-sameday: same-day `.N` tag rejected by fwParseTag(), release invisible to every node's Auto Update
  - TAG-DATE-1021: 10.19 tagged as 10.21 because 10.20 carries next-day date and compare is on MM.DD
  - up#1239 (tag parser): only `v<VER>` and `v<VER>.MM.DD` comparable
  - TAG-SUFFIX-1006: `.2` tag invisible even to nodes on 10.05
  - TAG-COLLISION-0912 / rel-upstream-tag-clash: fork tag with upstream's name clobbers on fetch
  - TAG-DAY-01: 11.22 tag carries next day's date
- Draft:
  - **Release name format is a protocol with the on-device parser:** the auto-update compares `v<VER>.MM.DD` only, so a same-day follow-up `.N` is invisible to every node (cl-tag-sameday, TAG-SUFFIX-1006, TAG-DATE-1018-1020), a tag older by date is never offered, and the project moved dates forward as a workaround (TAG-DAY-01, TAG-DATE-1021: the tag no longer shows the real day). Custom suffix tags (`v4.40a.hbserver`) are not comparable (up#1239); a fork tag named like an upstream tag clobbers at fetch (TAG-COLLISION-0912, rel-upstream-tag-clash). *Check:* test the on-device parser with the exact tag before pushing; gate the tag name against the documented grammar; `git fetch upstream --tags` and `ls-remote` before naming; never reuse a bare upstream tag; check the dev/prod channel build flag so local builds do not reset the channel (cl-au-dev-channel, G2-22).
- Grep: `fwParseTag` and its tests; `git ls-remote --tags upstream`

### G2-20 Stale committed or bundled binary
- Home: NEW SECTION "Verification Gates and Release Process" (place after §18)
- Status: new
- Rows: 5 | Yield: high
- Evidence:
  - 94ade18e: repo-root safeboot copies stale after RF-EU-RETIRE-01
  - 8daabd59: committed safeboot images stale (settings_schema.cpp and esp32_flash.cpp are part of the image)
  - 4b5767e4: committed safeboot images older than source
  - SAFEBOOT-STALE-BIN: same, replaced with published CI build
  - release cut (workflow-notes): flasher publish rewrites root bins; compare with CI assets every release
- Draft:
  - **A binary committed next to the source drifts from it:** the Safeboot image compiles `esp32_flash.cpp` and `settings_schema.cpp`, so any change to those shifts the image by 48 to 128 B, and the committed `safeboot*.bin` ships the previous release's Safeboot (94ade18e, 8daabd59, 4b5767e4, SAFEBOOT-STALE-BIN); the issue came back three times. Fleet nodes also stay on the old safeboot (P14). *Check:* list every committed binary and the source files it embeds; gate that a rebuild or the published CI asset equals the committed copy modulo the app-description sha (cl-esp32-not-reproducible); diff `safeboot*.bin` against HEAD empty before release (T-09); prefer fetching the binary from the release asset over committing it.
- Grep: `git ls-files '*.bin'`

### G2-21 CI release workflow: publish before verification and asset-set mistakes
- Home: NEW SECTION "Verification Gates and Release Process" (place after §18); cross-ref §10
- Status: new
- Rows: 13 | Yield: high
- Evidence:
  - AU-R-05: release published and Latest before asset uploads; background `mv &` + `wait` can publish a foreign-board image under another name
  - 6b409949: background `mv` with bare `wait` did not fail the job; a re-run could set a published release back to draft
  - up#1239 2.1: env built but its image not renamed or listed, missing from release
  - 1db054d9: `bootloader-s3-4.bin` matched the app glob, verify stopped at 70 of 68 assets
  - up#1285 lesson: support file (4 MB bootloader) treated like an application image
  - QA-AU-05: asset whose embedded marker env or tag differs from its file name
- Draft:
  - **The workflow publishes first and checks later, and its globs know nothing about new files:** background `mv ... &` with a bare `wait` hides a failing move (6b409949, up#1239 2.2); the release goes public and Latest before assets exist (AU-R-05); an asset-count check runs before upload; an env in `default_envs` is built but never renamed or listed (up#1239 2.1); a new support file matches the application glob and creates a bogus `.autoupdate` twin (1db054d9, up#1285); a build with a foreign board marker is published under another name (AU-R-05, QA-AU-05). Counts differ per release (66/68/69) and must be re-verified after tagging (REL-COUNT-ASSETS). A compile guard change can drop shipped commands without a compiler message (rel-field-command-scan). *Check:* workflow is `set -e`, sequential, builds draft, runs the asset verifier (marker env, tag, `.bin`/`.autoupdate` pair, count, byte-exact inflate of the twin), then publishes, and refuses to touch an already published release; a new env must name asset, `.autoupdate` yes/no and bootloader per flash size (R2-newenv); string-scan the built images for the field commands the release must contain; add scheduled runs via a separate workflow (NIGHTLY-CI: every step keys on `github.ref_name`). The release checker also guards decompression limits (AU-D11: 15-bit window, name length fits the device buffer for every env).
- Grep: `grep -n ' &$\|^\s*wait' .github/workflows/*.yml`; `grep -n 'artifactErrorsFailBuild\|draft' .github/workflows/*.yml`

### G2-22 Release withdrawn, re-cut, hand-built, or published by a tag push
- Home: NEW SECTION "Verification Gates and Release Process" (place after §18)
- Status: new
- Rows: 15 | Yield: medium
- Evidence:
  - rel-tag-publishes: pushing a `v*` tag publishes Latest with 69 assets and moves every node's Auto Update target
  - RELEASE-1106-ABORT: first tag run cancelled, release never published, tag moved
  - REL-OBJECTS-LOST: tags exist, release objects gone from GitHub
  - CI-QUEUE-1030 / CI queued runner: CI hung; local build published by hand, a late CI run can overwrite manual assets
  - REL-0831-REPLACED: same-day successive releases each replaced the previous
  - cl-au-dev-channel: local build without the dev-channel flag silently resets the stored channel
- Draft:
  - **Release is a one-way push, and the fallbacks are fragile:** a tag push publishes at once (rel-tag-publishes), so a wrong tag means deletes and re-cuts (RELEASE-1106-ABORT, REL-0906-REPLACED, REL-0831-REPLACED, REL-0921-DELETED); release objects vanish while tags stay (REL-OBJECTS-LOST); `gh release delete` keeps the tag unless asked (rel-release-delete-tag); the CI step has allowUpdates, so a queued run can overwrite a hand-built release (CI queued runner, CI-QUEUE-1030); a registry 502 forced a local build (3dc6ae72); a local build without `MC_BUILD_TAG` has an undated version and without `MC_AU_DEV_CHANNEL=1` resets the dev channel (rel-local-build-tag, cl-au-dev-channel); flasher publish rebuilds the pages branch and discards an unpushed commit (rel-flasher-keep-prune); flashing a node mid-soak ends the run (rel-flash-consent). *Check:* build a draft first (a `ci-proof` style tag) and publish only after asset verification; disable the CI workflow before a manual release or cancel first (force-cancel API); the release text says "built locally"; keep tag and release object in step and say which is removed; set the same build env vars in local fallback as in CI.
- Grep: none

### G2-23 Build not byte-reproducible: hash compare proves nothing
- Home: NEW SECTION "Verification Gates and Release Process" (place after §18)
- Status: new
- Rows: 5 | Yield: medium
- Evidence:
  - ESP32 app build reproducibility: two clean builds differ in about 150,997 bytes, pure address shift
  - SB-REPRO: Safeboot 711,600 vs 711,664 B on rebuild
  - 4b1d56d8: local rebuild differs from CI release images, flasher uses release images
  - cl-esp32-not-reproducible: compare RAM/flash regions, not hashes
- Draft:
  - **Hash or byte equality used as a verification:** ESP32 builds differ between clean builds (about 10 % of bytes), so "rebuild equals committed" fails and "bytes equal" proves nothing (SB-REPRO, 4b1d56d8). *Check:* compare sorted string tables or region sizes; verify a device against the published artifact, not a rebuild; noise limited to the app-description sha field is acceptable.
- Grep: none

### G2-24 Web flasher and manifest versus the release set
- Home: NEW SECTION "Verification Gates and Release Process" (place after §18); cross-ref §10
- Status: new
- Rows: 12 | Yield: high
- Evidence:
  - pages_flasher T3-S3: shared 8 MB bootloader written to 4 MB board, app abort-looped
  - pages_flasher t_deck_pro layout: app0 at 0x10000 where the manifest writes Safeboot, image never booted MeshCom
  - TM-47 (backlog-journal-1, changelog): `+` dropped in the hardware string, every legit flash needed `--force`
  - PF-01 / dc43fe5a / up#1242: released env vision-master-e290-otp missing from the flasher, wrong panel image
  - WF-05 / rel-boardmarker: flasher refuses images without the board marker, releases up to 10.20 cannot be re-published
  - WEB-AUTH-01: refused post-reboot login is "done but unverified", not "verified"
- Draft:
  - **A hand-kept table that mirrors the release set drifts:** the flasher's env list, hardware strings, chip names and partition layout live outside the build (PF-01: chip names kept in a hand table drift from the radio detection; TM-47: a regex dropped `+` so the wrong-board guard needed `--force`, defeating it; t_deck_pro layout wrote app0 where the manifest writes Safeboot; the shared bootloader of one flash size written to another board). Adding an env is four tables (L-06). Marker checks added later cannot re-stage older releases (WF-05). *Check:* derive the flasher list, partition offsets and bootloader from the build config per released env; one test per release env that the manifest layout equals the env's partition table and the bootloader header flash size matches the board; truncated or stale images fail the marker check; an unverifiable post-flash step reports "unverified".
- Grep: none

### G2-25 Build id or version constant used as a settings-layout reset condition
- Home: §20.1 Settings Schema Versioning (extends) and §16.2
- Status: extends (§20.1 covers a bump without a read-side gate; this adds: the version constant tied to the release date wipes fleets)
- Rows: 2 | Yield: high
- Evidence:
  - rel-flash-struct-version: FLASH_STRUCT_VERSION bump wipes fleet configs
  - REL-0821-WITHDRAWN: release withdrawn for a boot loop; FLASH_VERSION deliberately kept at 20260821 to avoid wiping settings
  - notes: FLASH_VERSION as layout key wiped settings on every dated release (88, neo-11, up#1102 7.1) (notes)
- Draft:
  - **The release date or build id decides whether settings are kept:** when the stored version differs from the compiled one the node wipes configuration, so every dated release can reset the whole fleet, and withdrawing a bad release requires keeping the constant on purpose (REL-0821-WITHDRAWN). *Check:* separate build id and layout generation; the layout constant moves only with a real settings-layout change (rel-flash-struct-version); test that two releases with different dates load the same stored blob.
- Grep: `FLASH_VERSION|FLASH_STRUCT_VERSION`

### G2-26 Public pages naming an old release
- Home: NEW SECTION "Verification Gates and Release Process" (place after §18)
- Status: new
- Rows: 2 | Yield: low
- Evidence:
  - PAGES-STALE: headline names 12.03, flasher card and footer still name 11.20
  - release cut zsh/node (workflow-notes): index.html card updated only in the link, stayed on 11.25
- Draft:
  - **Public page contradicts the release:** the headline updated but the flasher card, footer or date did not (PAGES-STALE); the card changed only in its link (release cut zsh/node). A release recipe also trips on the shell: a long `--check $apps` argument under zsh, node test output format. *Check:* grep the pages tree for the previous release string after the release; run the recipe's commands in the shell the recipe names.
- Grep: `grep -rn '<previous tag>' docs/presentation/`

### G2-27 Shared build and test environment breaks the gate
- Home: NEW SECTION "Verification Gates and Release Process" (place after §18); extends §18.3
- Status: new
- Rows: 13 | Yield: medium
- Evidence:
  - TG-run2: second session built in the same tree, build dir wiped, two envs red without a test failure
  - TG-wipe: any `platformio.ini` change wipes all builds, cold runs 20-40 min
  - REG-01 (34ea128e): stage 1 without the build-flags env var flipped the project checksum and wiped board images
  - Tasmota/safeboot envs overwrite CA bundle variables of the shared pio process
  - gate-isolation: CRLF fixtures converted in a fresh clone; two gitignored logs missing
  - bare `pio test`: walks every board env and flashes attached boards, T-Deck in ROM bootloader
  - reg-dirty-tree-attribution: verdict attributed to the wrong state when the tree is dirty
- Draft:
  - **Hidden shared state makes verdicts irreproducible:** parallel `pio` writers wipe the build dir (TG-run2), a different env-var set between stages flips the project checksum (34ea128e), editing `platformio.ini` forces a full rebuild (TG-wipe, build trap), Tasmota platforms share a pio process and overwrite CA variables (build_envs), TLS-intercepting proxy breaks package downloads (pio-proxy), a fresh clone converts CRLF fixtures and lacks gitignored logs (gate-isolation), a flaky timing test under load (ota_abort), a dirty tree attributes the verdict to uncommitted files (reg-dirty-tree-attribution), the tool prerequisite state is invisible (desk link_fix needs a pushed commit). `pio test` without explicit envs walks board envs and uploads to attached hardware (bare pio test), and device-side tests are blocked by hardcoded upload paths (C-15, F7-12). *Check:* one build process at a time with a lock; run the gate in a fresh clone at least once per release; name the uncommitted files in the report; run the gate with `-e` on explicit native envs; rerun a flaky test alone and confirm with repeated runs before blaming; record the tool versions used.
- Grep: `grep -n 'pio test' tools/*.sh docs/*.md` (any bare call)

### G2-28 Required check not actually required on the branch (classic; no MeshCom row)
- Home: NEW SECTION "Verification Gates and Release Process" (place after §18)
- Status: new
- Rows: 0 | Yield: medium
- Evidence: none in MeshCom history; general C/C++/embedded knowledge (nearest: tdeck-CI, TG-noserver)
- Draft:
  - **Branch protection does not require the check the process relies on:** a status check that is configured but not marked required, or a job renamed so the required name no longer exists, lets a red PR merge. *Check:* list the protection rules (`gh api repos/<o>/<r>/branches/<b>/protection`) and compare required contexts with the current job names; verify that a failing job blocks the merge button.

### G2-29 Cached build hides a clean-build failure (classic; no MeshCom row)
- Home: NEW SECTION "Verification Gates and Release Process" (place after §18)
- Status: new
- Rows: 0 | Yield: medium
- Evidence: none in MeshCom history; general C/C++/embedded knowledge (nearest: P14 "reuse gate build" freshness failure, TG-wipe)
- Draft:
  - **Incremental or cached build passes where a clean one fails:** stale objects, a header removed but still present in the cache, a generated file kept from an earlier tree. *Check:* the release build and one gate run start from a clean build dir (or a fresh clone); the cache key includes the config checksum and toolchain version.

### G2-30 Hotfix that skips the gate (classic; no MeshCom row)
- Home: NEW SECTION "Verification Gates and Release Process" (place after §18)
- Status: new
- Rows: 0 | Yield: medium
- Evidence: none in MeshCom history; general knowledge (nearest: L-07 "gate of the previous day", SOAK-UNBUILT-COMMIT)
- Draft:
  - **The urgent fix is the least verified change:** under time pressure the gate is run partially or on the previous tree, and the hotfix itself breaks another env. *Check:* a hotfix goes through the same gate on its final commit; a skipped step is listed with its reason in the release text.

## Top patterns

1. **A gate that passes on a broken instrument is worse than no gate.** The neo 8-env gate showed 40/40 green while the region check did nothing: the tool was not in the tested tree, the step tested the string "error" instead of the exit code, and "No such file" counted as pass; the CI RAM budget saw 5 of 33 envs because its header regex did not match the real log line (OTA-LOWHEAP-01). *Check:* for every gate step, feed a known-bad input and see it go red; assert a lower bound on the count of things examined and fail on zero; read exit codes, never pipe a gating command. → §NEW "Verification Gates and Release Process" (G2-01)
2. **Memory gates read the summary, not the tight region.** The PlatformIO summary said RAM 7.9 % on a T-Beam with 20 B of IRAM left; a guard that read dram0 only passed a build at 99.98 % of iram0 (MEM-03), and a summary line hid +20-25 KB of S3 static growth (06b3a6db). *Check:* gate every linker region from the map file against a baseline; fail on missing baseline or map; skip or waiver of the dynamic idle-heap gate is a release blocker (waived six times, HEAP-GATE-WAIVED). → §NEW (G2-06, G2-12)
3. **The gate must be as wide as the release.** Wave gates built 5-8 envs and the release failed 5 of 32 (P09); #1114 was green on seven default envs and failed the linker of four others and was reverted the same day (PR1114-REVERT); the gate linked no ESP32 board at all until TG-boards. *Check:* compare the released env list with the gate's; every gap is closed or printed as "not built". → §NEW (G2-04, G2-07)
4. **A change-based selector drops the readers of what changed.** `--changed` never ran four pytest files that read `src/` (BULK-A0-gate), and moving suites to a shared reader header dropped 26 suites (TG-sel2). *Check:* unknown path selects the full gate; a self-test registers every src-reading test; compare the include closure with the compiler's. → §NEW (G2-05)
5. **Hardening whose premise was never measured breaks production.** RM-GWRELAY keyed on a flag that gateways also set; AE-01 header-line limits failed every ESP32 AU download for about a day (notes); a fix report excluded a CRITICAL file as "not built" although it ships (F6-1). *Check:* capture real traffic or the artifact before and after; closing evidence names the call site; derive "built" from `default_envs`. → §NEW / Methodology (G2-17)
6. **The updater's tag grammar is a protocol.** `v<VER>.MM.DD` only: a same-day `.N` tag is invisible to every node (cl-tag-sameday, TAG-SUFFIX-1006), forcing next-day dates (TAG-DATE-1021); a tag push publishes Latest at once (rel-tag-publishes). *Check:* run the parser on the exact tag before pushing; draft release first. → §10 (G2-19, G2-22)
7. **CI publishes before it verifies.** Background `mv &` with bare `wait`, the release public before assets exist, and a bootloader matched by the app glob produced missing or foreign-board images (AU-R-05, 6b409949, 1db054d9). *Check:* `set -e`, draft, asset verifier (marker, tag, pair, count), then publish. → §NEW (G2-21)
8. **A committed binary drifts from its source.** The repo-root Safeboot images were stale three times (94ade18e, 8daabd59, 4b5767e4). *Check:* list committed binaries with the sources they embed; diff against the release asset. → §NEW (G2-20)

## Proposed new sections

- **"Verification Gates and Release Process"** (place after §18): scope is how verification gates, CI, review rules, the release recipe and the update channel can pass a broken build. P-ids: G2-01 to G2-07, G2-09 to G2-15, G2-18, G2-20 to G2-24, G2-26 to G2-30. Intro: "A green gate is evidence only if the instrument saw the target on the tree that ships. This section lists the ways the MeshCom gate, its selector, its memory guards, its CI release workflow and its release recipe reported green or shipped wrong while looking fine."
- Placed elsewhere: G2-08 in §18.4; G2-16 and G2-17 in the Methodology block and Appendix A; G2-19 as a new §10.4 "Update discovery and version tags"; G2-25 in §20.1/§16.2.

## Unassigned

None unassigned. Rows for a spot-check by the orchestrator:
- TOOL-SCAN, TOOL-DUP, TOOL-METRICS (from: quality): tool descriptions, no defect; placed in G2-16 as context only.
- 55dcdc90 (from: gitlog-1): a review record mapping finding ids to commits, no defect; placed in G2-16.
- up#1242 (from: issues-2) and dc43fe5a/PF-01 / PF-01 (tools-tests): same defect (no flasher entry for vision-master-e290-otp) as three rows; TM-47 appears in two gatherers (backlog-journal-1, changelog); RELNOTES-SIZE-01 in two gatherers plus a57fa00e and c4d61860 (same incident, 4 rows); OTA-LOWHEAP-01 header regex in two gatherers (5 of 33 vs 5 of 36 envs; counts differ between rows, both cited as written).
- "unverified" note: RadioLib pin row (workflow-notes, `(note, unverified)`) is cited in G2-04 only as a supporting item.
- G2-17 relies on notes-only ids (9696a3ba, 5b1e1da8 chain, N-13/F2-6) for two of its illustrations; the three primary rows are F6-1, RM-GWRELAY, AU-28/CI.

## Coverage ledger

rows in topic file: 212; assigned: 212; unassigned: 0; patterns: 30 (new 20, extends 10, covered 0); G2-28 to G2-30 are classics with 0 rows and count among the new
