# Running waves and measuring them (§3, §3.1, §7)

Part of the `orchestrate-waves` skill. Section numbers (§) are shared by all its files; the map is in
`../SKILL.md`.

## 3. Run the wave

- Harness-tracked agents re-invoke you when they finish. Don't busy-poll, don't read raw
  transcripts. To block until a condition holds use `Monitor`; a finished agent's result
  is the report it delivers; for a background shell, `Read` the end of its output file (never an agent's:
  that is its whole transcript); to end one use `TaskStop`.
- **No `sleep` polling — yours or an agent's.** A long command (build, gate, flash, soak) runs
  with `run_in_background: true`, and its completion notification re-invokes you; to wait on a
  condition (a marker in a log, a file appearing, a process ending) use one `Monitor` with an
  until-loop that exits on the condition. Never `sleep N; check` in a loop of turns: 1,237 sleep
  calls cost 18 h of wall-clock over four weeks (2026-10-10), and every check is one more full
  context re-read. Put the same rule in every brief that runs anything longer than a minute.
- When a wave lands, post a one-line interim status (what finished, what's outstanding) without
  being asked.
- **Every wait says what it waits for:** the blocker, an ETA, and what you will do if it is not
  done by then. Users asked "what are we waiting for" or "how much longer" 24 times.
- **Fill the barrier with read-ahead.** While wave N's writers run, dispatch `scout` agents for
  wave N+1: ownership mapping, code recon, log checks. Read-only work never conflicts with
  anything, so the dead time between waves is free parallelism.
- **Close what you open.** A barrier-filling watcher built on `tail -F | grep` never exits on its
  own, and they stack up unnoticed across a campaign. End the pipeline on the run's final marker
  (`sed '/=== overall/q'`) or TaskStop it the moment its verdict arrives, and never state a
  background task's state without checking it (`pgrep`, the task list, the tail of its output) —
  an empty output file is not evidence that it died.
- **Size fan-outs to the usage limits.** Never fan out on the top model or at `max`/`xhigh`
  effort. Dispatch at most ~8 agents per message and launch the next batch when one lands: one
  campaign ran 21 Fable `max` finders in parallel; all 21 died on the Fable limit and the session
  limit, and their spend bought nothing. A limit hit should cost one batch, not the whole fan-out.

### 3.1 Keep the orchestrator's context small

The orchestrator's own context is the largest single cost: over two weeks ~78% of its spend was
cache reads, at a median of 240k and a p90 of 550k tokens re-read on every turn. Every byte you
pull in is paid again on each later turn.

- **Send lookups to a `scout`: the main thread receives answers, not raw `sed` and `grep` output.**
  "Where is X set", "who calls Y", "which files does Z touch" go out as a question and come back as
  a conclusion with `file:line` references. Keep for yourself only the lines you are about to judge
  or edit and checks whose target you already know, including the §5 spot-checks. Estimated saving:
  about 8–10% (the owner's estimate, not measured).
- Bulky reads go to a `scout` that returns a terse summary: logs, transcripts, full test output,
  large files, `--info` dumps.
- The same locate-then-range rule from §2 applies to the reads you keep: `grep -n` first, then the
  range.
- Pipe gate and build output through `tail`, `grep -c` or a summary line before it reaches you.
- **Batch independent calls into one message.** Every turn re-reads the whole context, so the
  number of turns is the cost multiplier, not the number of calls. Scout dispatches and the reads
  you keep (line ranges, known-target greps, `ls` checks) that don't depend on each other go out
  together in one message — or as one Bash command chaining the reads. Over four weeks only 5% of
  orchestrator turns carried more than one call, while 29% were pure read-only recon ($614 at
  ~200k context each, 2026-10-10). Before sending a single read, ask what else you will need next
  and send it too.
- **One script for routine checks.** The recurring gate-adjacent checks (gate run, `git status`,
  `git diff --stat`, the `ls` of expected files) go out as one Bash command or one small script
  in the scratchpad, not as five turns.
- **No status-check turns.** Agents and background shells re-invoke you on completion; a turn
  spent asking "is it done yet" is a full context re-read that buys nothing. Between dispatch and
  notification, either do read-ahead (§3) or end the turn.
- **Make every wave boundary safe to compact, then keep going.** Once a wave is committed and its
  campaign docs are updated (§6), start the next wave in the same turn. End the turn only for a user
  decision or while agents or background commands are running. Claude Code compacts on its own; the
  docs carry the campaign across it. `/autocompact` (or `autoCompactWindow` in `settings.json`, tokens,
  100000–1000000) lowers the threshold; that is the user's setting, so suggest it, don't change it. Turns
  above 400k context cost $1,053 over four weeks (2026-10-10), and one undelegated session ran
  421 turns over 13 h at up to 512k context for $53 (2026-10-12) — about 40% of that day's
  orchestrated spend. Undelegated work has the same boundaries (PR pushed, release published,
  bench run reported): update the docs at each one.

## 7. Measure whether the rules work

A rule earns its place by moving an outcome, not by sounding right. Track per project, weekly:

- **Escaped defects per committed wave** (primary): typed user messages after a session's first
  orchestrator commit that report a bug, broken behaviour or carry a screenshot, divided by the
  session's orchestrator commits. Sample 20 hits a week by hand to keep the pattern honest.
- **Guards**, which a change must not worsen to buy its gain: rework rounds per committed wave,
  gate minutes thrown away (a full gate followed by a rework verdict or a rerun before the next
  commit), and machine incidents (out of RAM, overload, "what are we waiting for").

Baseline 2026-11-05 to 2026-12-06: 263 sessions, $8,932, first-pass advisor rework about 60%,
about 50 defect-like user messages in 1,970 typed ones. The extractor (`extract.py`, `stats.py`) and the
judged evidence are in `~/Documents/orchestrate-waves-retro-2026-12-06/`. Before adding a rule,
have a fresh agent that did not write it check it against recorded incidents.
