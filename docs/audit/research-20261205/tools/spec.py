"""Placement of condenser patterns in the audit checklist."""
import json, os, re

def R(prefix, *nums):
    out = []
    for n in nums:
        if isinstance(n, tuple):
            out += [f'{prefix}-{i:02d}' for i in range(n[0], n[1] + 1)]
        else:
            out.append(f'{prefix}-{n:02d}')
    return out

def S(key, title, pids, why='', **kw):
    return dict(key=key, parent=key.split('.')[0], title=title, pids=pids, why=why, **kw)

_d = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'patterns.json')))
_c2 = next(f for f in _d if f['file'].startswith('C2'))['parts']['proposed new sections']
_m = re.search(r'#### 27\.9[^\n]*\n(.*)', _c2, re.S)
REMEDY = _m.group(1).strip() if _m else ''

NEW_SUBSECTIONS = [
 S('2.6', 'Uninitialised Data and Stale Buffers', R('A1', (17, 23)),
   'Uninitialised data is the memory-safety class that tests rarely see, because the stack and the receive buffer happen to hold harmless bytes. Every hazardous MeshCom instance was found by a bench oddity, a corpus or a compiler warning, not by review: audit each variable that is read after an error path and each buffer that is reused.'),
 S('2.7', 'Heap Budget: Contiguous Blocks, Admission Gates and Measurement', R('A2', 8, 9, 17, (20, 25)),
   'Total free heap does not predict whether a request for one or two large contiguous blocks succeeds. Audit every large allocation as a block count and size against the largest block measured on an hours-old node of each board class, and audit every gate for the quantity and capability class it reads.'),
 S('2.8', 'Static RAM, IRAM and Link-Region Budget', R('A2', 10, 11),
   'Static data, IRAM and linked-in library code reduce the heap permanently and show neither in the PlatformIO `RAM:` line nor in a runtime heap monitor. Read each linker region from the map per environment and gate it against a committed baseline.'),
 S('3.7', 'Unnecessary Delays and Blocking Calls', R('B2', (1, 17), 39, 43, 44),
   'Starvation (3.4) and over-polling (3.6) describe the watchdog and the CPU; this subsection covers the third cost of a time call, the latency it adds to everything else on the same task. Every delay, wait and blocking library call on the loop task, in a callback or under a lock must name its cause, its task and its upper bound, and be visible in a measured gap marker.'),
 S('3.8', 'Check-Then-Act, Stale Generation and Re-entrancy', R('B1', 2, 15, 16, 18),
   'A lock around each step is not a lock around the operation. Look for decisions made in one critical section and acted on in another, for deferred actors that wake after the world moved on, and for callbacks that change the slot their caller is still working on.'),
 S('3.9', 'Execution-Context Map and Premises', R('B1', 9, 31),
   'Every concurrency argument rests on an assumption about where a function runs. Build the map (task, priority, core, per platform) before accepting one, and treat comments and diagrams as unverified.'),
 S('3.10', 'Verifying the Concurrency Fix Itself', R('B1', (10, 13), 37),
   'Nearly every concurrency fix in MeshCom needed a second pass. Check that the fixed variable has a reader and a writer on different contexts, that nothing inside the new critical section blocks, and that no atomic or lock was added where one task owns the data.'),
 S('4.5', 'Parsing and Validating Untrusted Input', R('C3', (1, 7), 11, 15, 19, 20, 22, 23),
   'A value is only validated if every path that can write it passes the same check: console, web, BLE, JSON import, remote command and the boot load of stored values. The failure classes below appeared when one door was checked and its siblings were not, when the parser accepted more than the executor understood, and when text and framing shared one alphabet.'),
 S('7.5', 'Signed Remote Commands: Lockout, Replay and Key Sharing', R('D2', 29, 30, 31),
   'A remote command over a mesh is rejected silently, relayed in copies and replayed from a sniffed capture. Check what counts as a failure, who is locked out, and what a captured frame still does.'),
 S('8.3', 'BLE Transport and Session Robustness', R('F2', (24, 27), 29, (31, 34)),
   'The BLE link carries the app\'s whole view of the node, and most of its defects are silent: a frame cut at a limit nobody checked, a queue that dropped without a count, a session that inherited the previous phone\'s state. Audit the budget, the counters and the reset point of each, not only the pairing.'),
 S('10.4', 'Update Discovery, Version Tags and Flashing Procedure', ['G2-19', 'F2-47'],
   'An update is the one operation that can turn every node in the field into a brick, so every step before the first destructive write must be provable and every failure after it must land in a defined state. This subsection covers the steps around the image: how a node decides that an update exists, and how an image reaches a board by hand.'),
 S('10.5', 'TLS Client Verification', ['D2-38', 'F2-23'],
   'A TLS client is only as strict as its compiled library. Read the effective configuration and prove with a bad certificate that the check can fail.'),
 S('12.5', 'Power, Battery and Sleep', R('F1', 29, 30, 31, 33, 34, 35, 44, 51),
   'Power code fails at the boundaries nobody exercises on the bench: no cell fitted, a button held while sleeping, a latched pad after wake, a pack below its cell limit. Each check is a wake-cycle or absent-hardware test per board.'),
 S('12.6', 'USB, Console and Serial-Port Behaviour', R('F1', 19, 43),
   'The console is an execution context: a print can block the loop for 100 ms, a port open can reset the board and a log taken over USB can start minutes after boot. Audit the path from `Serial.print` to the host and the tools that open the port.'),
 S('14.6', 'Wire Format, Byte Budgets and Frame Compatibility', R('D2', (1, 4), (6, 10), 12, 13, (15, 19)),
   'A LoRa frame crosses several length limits and several implementations, old and new. The bug is usually the limit that was checked instead of the one that applies, or the node that re-encodes what it should have forwarded. Audit each frame by its worst case, its oldest relay and an independent byte-exact vector.'),
 S('15.5', 'Latches, Gating and Reset: State Lifecycle', R('S', 4, 5, (8, 11)),
   'Most state-machine bugs in the MeshCom history were not missing switch cases but state that is set on one path and not cleared on another, a service nested in an unrelated block, or an order of init steps nobody enforced. Audit each flag by listing every setter and clearer, and each service by reading the conditions that enclose its start, stop and retry calls.'),
 S('15.6', 'Mesh Flooding, Relay and Channel Access', R('D1', 14, 22, 23, 27, 28, 29, 34, 42, 43),
   'Every relay decision either adds a copy to a shared half-duplex channel or removes the only path to a node, so the failure is rarely a crash and almost always a distribution (airtime, order, latency). Audit each hold, cancel, class and ordering rule against the measured arrival rate and against the topology it assumes.'),
 S('15.7', 'Delivery Status and ACK Semantics', R('D1', 4, 18),
   'A node reports "sent", "heard", "gateway-acknowledged" and "delivered" from different frames on different paths, and users act on them. Write the status lattice, then check every writer, every ingress twin and every counter against it.'),
 S('15.8', 'Gateway and Server Bridge Safety', R('D1', 12, 13, 40, 41),
   'A gateway is a second ingress and a second egress with its own copy of every check. Drift between the RF and server paths, and flags that mean "touched by a gateway", account for a large share of the field failures.'),
 S('15.9', 'Store-and-Forward Node Safety', R('D1', 36, 37),
   'A store node turns every delivered copy, echo and retry into a possible second delivery. State the event table against slot state and the classes that may be held.'),
 S('16.4', 'Settings Write Paths, Defaults and Persistence Formats', R('S', 14, 20, 21, 22, 23, 30),
   'A setting has many writers, a default, a unit, a range, a name that is also its storage key and a stored format. The bugs sit where two of these disagree, and none shows in a green test run on one board with a fresh flash.'),
 S('17.7', 'Testability Seams and Twin Tests', R('E1', (26, 29)),
   'Code that cannot be compiled in a host test is unverified however many bench runs pass. Measure how much of `src/` no native environment covers and check that welded decisions were carved into Arduino-free headers. Where the code stays welded or two copies must stay apart, a test pins the behaviour (source pin, twin test) and the audit checks that the pin can fail.'),
 S('17.8', 'Global State, Overloaded Fields and Lockstep Tables', R('E1', 22, 23),
   'A value with two meanings, or a fact spelled in six places, fails the first time a consumer or a field is added. List the writers and readers of every flag, bit, sentinel and settings field and prefer one schema that generates all the tables. See 1.5 for the extern census and 16.3 for shadow state.'),
 S('17.9', 'Clock, Time Zone and DST', R('B2', (30, 34), 45) + R('X', 14, 16, 18, 19),
   'The wall clock is a separate and weaker resource than `millis()`: it may be unset, stepped, written from several sources and shifted by an offset. Audit every consumer of wall time for "no clock", every setter for rank and validation, and every conversion for exactly one offset application.'),
 S('17.10', 'Timers, Holds and Rate Limits', R('B2', 35, 36, 37, 38, 42) + R('X', 17),
   'A timer defect rarely fails a unit test because the state it needs (idle passes, a continuous event stream, a changed cadence) is not set up. For every timer and limiter name the stamping site, the re-arm events and the worst-case wait, and test with an event stream that never stops.'),
 S('18.5', 'Formal Verification and Bounded Model Checking', R('G1', (41, 47)),
   'A formal result is a test of the model and the harness first, and of the code second. Check that each property is a consequence and not a restatement of a guard, that a red twin and a reachability witness exist, that the runner can tell a violation from a tool error, that the model is tied to the code by a drift check, and that the code is shaped (small pure core, explicit lengths, no globals, bounded loops) so that the checker finishes within its budget.'),
 S('18.6', 'Test Gates, Analysis Tools and Bench Harnesses as Instruments', R('G1', 13, (27, 31)),
   'A verdict from a broken instrument is void. Treat the gate script, the log analyser, the lint and the bench harness as code under test: each needs a positive control, a count floor, an exit-code based verdict and fixtures copied from the current firmware. Section 29 covers the gate and release process around them.'),
 S('19.6', 'Floating-Point Hazards', R('C1', (1, 7)),
   'A float is a number plus a set of values that are not numbers; every producer must reject them at the boundary and every build flag that changes their semantics must be known. The checks cover where NaN enters, how it reaches flash and the air, and why a guard can be compiled away.'),
 S('19.7', 'Units, Signs and Sentinels', R('C1', (8, 11)),
   'Most type bugs that survive the compiler are meaning bugs: the type is right and the unit, the sign or the "unknown" marker is not. For every number that crosses a platform, an API or a storage boundary, state its unit, its legal range and its representation once, and test the extremes.'),
 S('19.8', 'Platform and ABI Differences Between Host Tests and Target', R('C1', 15, 16, 19, 20),
   'A green native suite proves behaviour on the host compiler, the host libc and the host ABI. Every construct that depends on any of the three needs a target-side check or a lint, because the failure appears only on the board.'),
 S('19.9', 'Integer Overflow, Wrap and Promotion', R('X', 3, 4, 5, 7, 8),
   'Integer arithmetic wraps silently, and it wraps at a different width on the host than on the target. Audit every narrow type that meets a length, a count, a unit conversion or a counter, and check which warning flags and sanitizers would have seen it. See 4.4 for size calculations, 19.1 and 19.2 for narrowing and signedness, 17.5 for the millis wrap.'),
 S('20.6', 'Board Bring-Up and Pin Policy', R('F1', 23, 24, 26, 27, 28, 48),
   'A board is a pin table, a polarity table and a power table; copying the nearest variant copies its errors. Check each variant against the schematic and with a pin-uniqueness `static_assert`.'),
 S('20.7', 'Build Inputs, Third-Party Patches and Reproducibility', R('E2', 25, (27, 33), 38),
   'The firmware is built from more than the repository: a shared package store, build-time patch scripts, prebuilt framework libraries, a pinned cross compiler, board JSON files and shell variables all change the image. For each input ask whether it is pinned, whether two builds of one commit are the same, and whether the artefact proves the change is there.'),
 S('22.7', 'Network Resilience: Link, Addressing and Library Boundaries', R('F2', 1, 2, 3, 5, 6, (8, 11), 13, 14, 15, 17, 22),
   'A node that loses WiFi, or whose server goes quiet, must keep doing everything else: the loop keeps running, LoRa keeps relaying and the node recovers without a reboot. The patterns are the ways MeshCom nodes failed that test: a blocking call, a liveness check that only saw the link, a recovery step that dropped valid state, or a library wait with no bound.'),
 # ---- 27 Silent Failures
 S('27.1', 'Ignored Return Values of Fallible Calls', R('C2', 1, 2, 3, 4, 6, 7, 8),
   'A call whose failure nobody reads fails without a trace. Ask at each fallible call who learns that it failed: the caller, the operator, a counter.'),
 S('27.2', 'Checks That Cannot Fail', R('C2', 9, 10, 11),
   'A status function that always returns the same value, a guard that cannot fire and an error branch that falls through to the success return all look like error handling and handle nothing. See 28.3 for tautological conditions in general.'),
 S('27.3', 'Success Reported Without the Work', R('C2', 12, 13, 14),
   'The reply, echo or log line is what the operator and the client act on. If it is sent before the work, regardless of the result, or after a clamp that changed the request, the failure is reported as success. See 26.1 to 26.3 for the apply-path checks.'),
 S('27.4', 'Failures Invisible by Construction', R('C2', 15, 16, 26, 27),
   'A failure line behind a debug flag, or compiled out of the release image, does not exist in the field. Diagnosis then needs a new build on a node that already failed.'),
 S('27.5', 'Silent Loss: Drops and Truncation', R('C2', 17, 18, 19),
   'Rings, queues and frames have limits; what matters is whether hitting one leaves a count and a marker. The project rule: refuse at the sender with a visible error, skip at the relay with a logged line, never cut silently.'),
 S('27.6', 'Fallback Values as Data', R('C2', 20, 5),
   'A failed read that returns 0, the last value or a default becomes a plausible measurement, is averaged, persisted and transmitted. The fallback must be distinguishable from data at every consumer.'),
 S('27.7', 'Status Definitions and Sender Feedback', R('C2', 23, 24, 25),
   'Queued, sent, heard, acknowledged and delivered are different facts. A status that blurs them tells the user a message arrived when it never left the node. See 15.7.'),
 S('27.8', 'Diagnostics and Instruments', R('C2', 21, 22, 28, 29),
   'A failure path without a trace turns every field report into a new instrumentation campaign, and a tool that exits 0 with no data turns a broken measurement into a pass. See 18.6 and 29.1.'),
 S('27.9', 'The Remedy Set', [], '', text='The rule stated positively, as the MeshCom project converged on it:\n\n' + REMEDY),
 # ---- 28 Structural Health
 S('28.1', 'File and Function Size, Complexity and Nesting', R('E1', 10, 11, 30, 31, 32),
   'Size is a defect source, not a style matter: a function nobody can hold in their head is changed by pattern-matching on its neighbours. Measure first (lines, cyclomatic complexity, nesting depth and preprocessor directives per function; externs per header), then read the worst offenders.'),
 S('28.2', 'Tangled Control Flow', R('E1', 14, 15, 16, 33),
   'Flag variables that steer distant code, early exits that skip a shared tail and a service gated inside an unrelated block hid or caused field bugs in MeshCom. See 26.5 for the prefix-matching command ladder and 15.5 for the state side of the same defects.'),
 S('28.3', 'Tautological Conditions, Dead Code and Drifting Comments', R('E1', 17, 19, 25),
   'A condition that cannot be false, a branch no build target reaches and a comment that restates code that has since changed all tell the reader something untrue. See 27.2 for always-true returns, 20.5 for never-defined guard macros and 18.4 for tautological tests.'),
 # ---- 29 Verification Gates and Release Process
 S('29.1', 'Gate Instruments That Cannot Fail', R('G2', 1, 2, 3, 9, 27, 29),
   'A green gate is evidence only if the instrument saw the target. Each form below reported green on a broken tree.'),
 S('29.2', 'Gate Scope Versus Release Scope', R('G2', 4, 5, 7, 10, 11, 28),
   'The gate must cover what ships: every released board, the tree that is tagged, and every reader of a changed file.'),
 S('29.3', 'Memory and Size Gates', R('G2', 6, 12, 23),
   'A memory gate that reads the summary line, or that is waived for one release, lets the tight region overflow unnoticed. See 2.7 and 2.8.'),
 S('29.4', 'Review, Description and Porting Discipline', R('G2', 13, 14, 15, 30),
   'A review is scoped by what the description claims and by the environments it built. Both drift from the diff.'),
 S('29.5', 'Release Mechanics', R('G2', 18, 20, 21, 22, 24, 26),
   'Release steps fail fleet-wide and after the tests have passed: a tag the updater cannot parse, a stale bundled binary, a publish before the assets are verified. See 10.4 and 20.1.'),
 # ---- 30 Display, UI
 S('30.1', 'Display Drivers, Toolkit Context and Redraw', R('U', 1, 2, 3, 14, 16),
   'The wrong driver, a draw call from the wrong task and a missing invalidation all end in a display that looks alive and shows nothing true.'),
 S('30.2', 'Input State Machines and Hidden Input State', R('U', 4, 12, 17, 18),
   'Buttons, keys and touch are small state machines; edge versus level, repeat, long press and a persisted lock each produced a device that looked dead.'),
 S('30.3', 'Readouts, Status Indicators and Operator Feedback', R('U', 6, 9, 10, 15, 20, 22, 23),
   'A display or web page is the only evidence an operator has of what the firmware does, so a wrong glyph is a functional defect. Audit each readout for its data source. See 26.1, 26.2 and 27.7.'),
 S('30.4', 'One Rule on Every Display Family', R('U', 11, 13),
   'A setting, a charset fold or a truncation rule applied on one display family only is the UI form of the platform-twin drift in 17.6.'),
 # ---- Appendix C
 S('C.1', 'Diagnosis and Measurement', R('W', (1, 10))),
 S('C.2', 'Verification and Fix Process', R('W', (11, 15), 32, 33) + ['G2-16', 'G2-17', 'G1-40']),
 S('C.3', 'Agent and Tool Traps', R('W', (16, 22), 29, 30)),
 S('C.4', 'Bench Traps', R('W', (23, 27), 31)),
 S('C.5', 'Upstream, Git and Release Hygiene', R('W', 28)),
]
for s in NEW_SUBSECTIONS:
    if s['key'].startswith('C.'):
        s['parent'] = 'C'

NEW_TOP = [
 dict(key='27', heading='27. Silent Failures',
      intro='The project rule is **no silent fails**: every failure must be visible (a log line, a counter, an error reply) and must never be reported as success. The audits that found most defects in this family did so by asking, at each fallible call, who learns that it failed. The subsections follow the call, the reply, the counter and the instrument in that order. Sections 25.1, 25.4, 26.2, 26.3 and 3.5 hold the older, shorter entries for the same family.'),
 dict(key='28', heading='28. Structural Health: Size, Control Flow, Dead Code',
      intro='Structure is a defect source, not a style matter: in the MeshCom audits the oversized dispatcher, the flag chains and the guards that cannot be false hid or caused field bugs. Measure first, then read the worst offenders for control flow that skips a tail or gates a service inside the wrong block. Duplication is in 17.6, testability in 17.7, global state in 1.5 and 17.8.'),
 dict(key='29', heading='29. Verification Gates and Release Process',
      intro='A green gate is evidence only if the instrument saw the target on the tree that ships. This section lists the ways the MeshCom gate, its change-based selector, its memory guards, its CI release workflow and its release recipe reported green or shipped wrong while looking fine.'),
 dict(key='30', heading='30. Display, UI and Operator Feedback',
      intro='A display or web page is the only evidence an operator has of what the firmware does, so a wrong glyph is a functional defect, not polish. Audit each readout for its data source, each draw path for its task and each display family for the same rule.'),
 dict(key='C', appendix=True, heading='Appendix C: Audit and Fix Workflow Traps',
      intro='The firmware defects in the numbered sections are found by reading code; this appendix is about the ways the finding, the measurement and the fix go wrong around the code. Every item cost hours to days on a real project: treat each as a check on your own process before you report a root cause, call a fix done, accept a subagent\'s report or touch a bench board.'),
]

OVERRIDES = {}
POST = [
 (r' plus shifted time \(287\);', ' plus shifted time;'),
 (r'setter transforms \(422\)', 'setter transforms'),
 (r'; up#1019 \(vendor TinyGsm sprintf\)', ''),
 (r'W3-1, OPT-07', 'OPT-07'),
 (r'(?<![\w/])src/web_functions\.cpp', 'src/web_functions/web_functions.cpp'),
 (r'(?<![\w/])src/web_setup\.cpp', 'src/web_functions/web_setup.cpp'),
 (r'tools/nano_printf_lint\.py', 'test/golden/nano_printf_lint.py'),
 (r'`test/main\.cpp:662-701`', '`test/test_batt_pipeline/test_main.cpp`'),
 (r'\(`src/t-deck/lv_conf\.h`, CQ-04', '(`src/t-deck/lv_conf.h` at the time, CQ-04'),
 (r'234 `save_settings\(\)` call sites ignore the (?:bool|return)', 'about 240 `save_settings()` call sites never see the result: the nRF52 function returns a bool that no caller reads and the ESP32 function returns `void`'),
 (r'; Note for the orchestrator:.*?confirmed instance\.\.', '.'),
 (r'\(list in `/tmp/audit-research/w2/macro-never-defined\.txt`; each hit', '(each hit'),
 (r'cat /tmp/audit-research/w2/macro-never-defined\.txt\s+# 40 candidates', '# scan result 2026-12, 40 candidates'),
 (r' \(`/tmp/audit-research/boolscan\.py` style\)', ''),
 (r' \(F2-bench note in the pattern notes\)', ' (F2-bench note)'),
 (r'\( unverified note\)', '(unverified note)'),
 (r'\(notes:? ', '('),
]
SEE_ALSO = {
 '3.5': '§27.5 (every full branch of a ring, queue or FIFO has a named counter).',
 '4.4': '§19.9 (integer overflow, wrap and promotion in general).',
 '16.2': '§27.1 (write results are checked and surfaced), §16.4 (write paths, defaults and stored formats).',
 '17.5': '§17.9 (wall clock, time zone and DST), §17.10 (timers, holds and rate limits), §19.9 (integer wrap in general).',
 '17.6': '§17.7 (twin and differential tests), §28 (structural health), §30.4 (one rule on every display family).',
 '18.3': '§20.5 (guards and flags that do nothing), §20.7 (build inputs and reproducibility), §29 (gates).',
 '18.4': '§18.5 (formal proofs that prove nothing), §18.6 and §29.1 (instruments and gates that cannot fail), §27.8 (tools that exit 0 with no data).',
 '19.1': '§19.9 (integer overflow, wrap and promotion), §14.6 (length fields on the wire).',
 '25.1': '§27.1 (ignored return values, with census counts and grep recipes), §27.2 (checks that cannot fail).',
 '25.3': '§18.3 (the recommended warning set and what each flag found), §20.5.',
 '25.4': '§27.4 (a failure line is never gated by a debug flag or compiled out).',
 '26.2': '§27.3 (reply or echo before the work, replies that do not depend on the result).',
}
TOC_EXTRA = ['', '**Appendices:** [A: Audit Execution Guide](#appendix-a-audit-execution-guide-for-ai-agents) · [B: Prescriptive Coding Rules](#appendix-b-prescriptive-coding-rules-for-esp32nrf52-iot-firmware) · [C: Audit and Fix Workflow Traps](#appendix-c-audit-and-fix-workflow-traps)']
REPLACE = [
 ('When citing, keep the project prefix.',
  'When citing, keep the project prefix. The `N`-checks and every citation added in the 2026-12 revision use the MeshCom fork\'s own identifiers: defect-catalogue, backlog and campaign IDs (`N-nn`, `F2-n`, `TM-nn`, `AU-nn`, `TXP-01` and so on), short commit hashes, `up#nnn` for upstream icssw-org issues and pull requests, and suite names. "census" marks a count taken from the live source on 2026-12-05: an observation with a tested grep, not a confirmed defect. A pattern marked "classic" has no MeshCom instance and comes from general C/C++ and embedded knowledge.'),
 ('> **Audit modes.** Two scopes, run the right one:',
  '> **Treat your own process as a suspect too.** A root-cause claim, an audit row and a plan premise are hypotheses until measured, and a fix is unverified without a failing before-run. Appendix C lists the workflow traps (diagnosis, verification, agents, bench).\n>\n> **Audit modes.** Two scopes, run the right one:'),
 ('> **Last updated:** 2026-07-12 (revised',
  '> **Last updated:** 2026-12-05 (third revision: mined the MeshCom fork\'s whole recorded history for failure patterns: all test suites, the defect catalogue, formal reviews of the buffers and protocols on UDP, LoRa, BLE and WiFi, root-cause analyses, campaigns, backlog, commit and PR history, 453 upstream issues, and a census of the live source. 687 patterns were merged: new bullets and grep recipes in the existing subsections, 34 new subsections (2.6 to 2.8, 3.7 to 3.10, 4.5, 7.5, 8.3, 10.4, 10.5, 12.5, 12.6, 14.6, 15.5 to 15.9, 16.4, 17.7 to 17.10, 18.5, 18.6, 19.6 to 19.9, 20.6, 20.7, 22.7), the new sections 27 Silent Failures, 28 Structural Health, 29 Verification Gates and Release Process, 30 Display and UI, Appendix C, and the N-series in the "Highest-Yield" block.)\n> **Previous revision:** 2026-07-12 (revised'),
 ('→ **M-checks**. Both are the classes',
  '→ **M-checks**; the review of the MeshCom fork\'s whole defect history (2026-12) → **N-checks** at the end of this block. All are the classes'),
 ('pass `SIZE-1` to `read()` or size the buffer `+1`.',
  'pass `SIZE-1` to `read()` or size the buffer `+1`. Prefer the `+1` buffer: on arduino-esp32 a short read leaves the rest of the datagram queued and later datagrams are ignored (MeshCom UDP-02), so a `SIZE-1` read needs a flush.'),
 ('(f) **test-can-it-fail** (§18.4).',
  '(f) **test-can-it-fail** (§18.4). The MeshCom history review (2026-12) added five lenses that each found defects the first six missed: (g) **silent failure** — who learns that this call failed? (§27), (h) **numeric text and arithmetic** — NaN, exponent notation, decimal comma, wrap, units (§4.5, §19.6, §19.7, §19.9), (i) **time** — delays, blocking calls, clocks and timers (§3.7, §17.5, §17.9, §17.10), (j) **structure** — size, control flow, dead and tautological code, global state (§28, §17.7, §17.8), (k) **build and gate** — flags that do nothing, environments that lose the warning set, gates that cannot fail (§18.3, §20.5, §20.7, §29). Read Appendix C before reporting a root cause or calling a fix done.'),
 ('   - Settings: 20.1 (schema versioning — silent data corruption on upgrade)',
  '   - Settings: 20.1 (schema versioning — silent data corruption on upgrade)\n   - Added 2026-12: 2.6 (uninitialised data), 4.5 (parsing untrusted input), 14.6 (wire format and byte budgets), 10.4, 10.5 (update discovery, TLS verification)'),
 ('   - Tests: 18.4 (tests that cannot fail; untested security-critical modules)',
  '   - Tests: 18.4 (tests that cannot fail; untested security-critical modules)\n   - Added 2026-12: 27 (silent failures), 2.7 (heap budget), 3.7 to 3.10 (blocking calls, check-then-act, context map, verifying the fix), 7.5 (signed remote commands), 8.3 (BLE transport), 12.5 (power and sleep), 15.5 to 15.9 (state lifecycle, relay, delivery status, gateway bridge, store-and-forward), 16.4 (settings write paths), 17.9, 17.10 (clocks, timers), 19.6 to 19.9 (floating point, units, host versus target, integer wrap), 20.7 (build inputs), 22.7 (network resilience), 29 (gates and release)'),
 ('   - Tests: 18.1, 18.3 (coverage, build warnings)',
  '   - Tests: 18.1, 18.3 (coverage, build warnings)\n   - Added 2026-12: 2.8 (static RAM budget), 12.6 (USB and console), 17.7, 17.8 (testability, global state), 18.5, 18.6 (formal verification, instruments), 20.6 (board bring-up), 28 (structural health), 30 (display and UI)'),
]
