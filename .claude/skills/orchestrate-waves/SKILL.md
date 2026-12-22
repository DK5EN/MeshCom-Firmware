---
name: orchestrate-waves
description: Safe multi-agent dispatch mechanics — file-ownership mapping, disjoint-file parallelism, shared-resource ownership, model/effort tiering, brief hygiene, gate-after-wave, advisor gate before commit, per-wave campaign state, shared-tree defense, resume-don't-respawn. Use before launching 2+ writer subagents, when a task decomposes into 3+ delegable subtasks, or when running a multi-wave campaign. Trigger on "parallelize this", "dispatch subagents for this", "run this as waves", "break this into parallel tasks". Not needed for a single read-only Explore agent.
---

# Orchestrate Waves

**After a compaction, re-read this file and the reference for your next step before the next dispatch
or gate.** Put that line, with this file's path, into the campaign's resume doc too: only the start of a
skill survives a compaction, and reference files do not.

Concurrent subagents that write to overlapping files clobber each other and emit phantom errors. The
same happens in a shared build cache, test runner, device or port. This skill prevents both.

| Before you                        | Read                               | Sections     |
| --------------------------------- | ---------------------------------- | ------------ |
| plan waves or assign files        | `references/plan-and-ownership.md` | §0, §1, §1.1 |
| write any brief                   | `references/briefs.md`             | §2           |
| choose a model or effort          | `references/models.md`             | §2, §2.1     |
| run the first wave, or measure    | `references/running.md`            | §3, §3.1, §7 |
| gate, commit, or recover an agent | this file                          | §4 to §6     |

## 0 to 3 in short (the references hold the full rules)

- **Plan first** and get approval, unless told "just implement": waves, ownership table, model and
  effort per agent, cost, open questions. 3+ waves or 4+ writers: a fresh Opus plan critic first.
- **One owner per file.** List every file per task. Disjoint sets run in parallel; a shared file is
  carved out for the orchestrator or the tasks are serialized. No agent-made worktrees.
- **One owner per shared resource**: build target, test DB, port, device. At most 3 concurrent
  compiles; solvers and model checkers only when the user asked.
- **Snapshot `git rev-parse HEAD` and `git status --short`** into the campaign doc at wave start:
  other sessions write to this tree too.
- **A repo's `.claude/agents/` overrides `~/.claude/agents/`.** Diff the copies before the first wave; an
  old copy silently drops rules.
- **Every brief** states the exclusive file set, no git, banned outward-facing and expensive actions,
  acceptance checks (one on the real surface), scoped verification, and a report of at most 15 lines.
- **Every Agent call passes model and effort.** Writers `implementer` (Sonnet, medium); rework a
  fresh one at high; advisor `general-purpose` on Opus, medium; recon `scout` (Haiku). No Fable.
- **Never poll.** Agents and background commands notify you. Say what you wait for, with an ETA.

## 4. Gate after the wave, never during it

Run the gate only once **all** agents in the wave have returned, in this order:

1. **`ls` every file the wave was supposed to produce**, before reading any report. A file that
   vanished (§2, third-path rule) is invisible in every agent's self-report — the agent that
   deleted it verified the deletion and called that a pass.
2. **Apply the orchestrator-owned hotspot edits** (the carved-out integration files from §1),
   and **resolve every shared-module request**: extract or export the code into the one shared
   module, point all callers at it, and delete any `TODO(shared-module)` stub. Run the repo's
   duplicate check if it has one.
3. **Cheap checks first:** size check, format check, lint, typecheck and the wave's own targeted
   tests. They take minutes; a size or format red found in the first minute of a 25-minute full
   gate costs the whole run. This step may run in parallel with step 4; only the full gate (step 6)
   waits for APPROVED.
4. **Advisor pass for any wave that changes behavior, before the full gate.** Dispatch one
   independent reviewer, a fresh `general-purpose` agent, `model: "opus"`, `effort: "medium"`,
   against the wave's diff and its acceptance checks: `fable-review` in its "advisor pass on an
   existing diff/PR/wave" mode, which skips the finder fan-out. It returns APPROVED or a rework
   list; verify its claims yourself before acting (on a Sonnet orchestrator: pass them on
   unverified, §2.1 item 3).
   - **Must-fix items** beyond the tiny-rework size (§2) go to a fresh implementer at high (§2
     table); re-run the advisor on the rework diff. A second rework list for the same wave you take
     yourself at `/effort high` (§2). **Small should-fix items** you apply yourself with their test. **Nothing is
     dropped silently:** a deferred item goes to the campaign doc's follow-up list and gets a wave;
     items labelled non-blocking have turned out to be real bugs.
   - **Expect rework.** First-pass rework ran at about 60% (2026-11/12): Sonnet medium 62%, Sonnet
     high 61%, Opus-written code 53%. In a classified sample, 70 of 83 real rework verdicts (84%)
     held a blocking defect. That is the yield of review, not a weak
     writer. The lever is the writer's own cheap checks (§2), not a bigger model or a softer advisor.
   - **Lenses by trigger**, next to the generalist advisor: a real-input lens (malformed, oversized
     and hostile input; a real client against the real service) for parsers, hardening and
     network, OTA or protocol paths; a UI lens with the project's UI rubric for UI waves. Test
     reversal is not a lens; step 5 covers it. The full lens team (`fable-review` finder fan-out)
     runs at campaign end. A
     header-size cap passed the host gate and two generalist advisors, then broke every OTA
     download; a real-input lens found it in 4 minutes afterwards.
   - Docs-only, test-only and mechanical waves may skip the advisor: say so in the wave report. To
     save wall-clock, start the advisor on an agent's file set as soon as that agent returns and
     its files check out; the whole-wave diff still gets one final look.
5. **Reproduce the sharpest proof yourself:** run the wave's key regression test against the
   unfixed code (red) and with the fix (green), plus one mutation of the fix (red again), under
   `timeout` or in a capped container (§1.1). A test that passes with the fix reverted fails the
   wave. Writers' "red before" claims were wrong often enough (an ImportError counted as red, a
   before-run only inferred from reading the code) that this check belongs to the orchestrator.
6. **Run the full local gate once, on the approved state:** lint, typecheck, format-check, the real
   test suite, plus the whole-env runs no writer was allowed to run. This is the only place the
   full suite runs, so it is the first whole-tree check, not a redundant one. A full gate run in parallel
   with the advisor was thrown away after a rework verdict about 16 times in 9 sessions. In a fix
   campaign the user asked to batch, one sweep gate at the end replaces the per-wave full gate;
   each per-wave commit still needs steps 3 to 5 and 8 green, and the sweep gate runs before anything
   leaves the branch.
7. **Rebuild clean and sequentially** when the wave shared a build target, or when any agent
   reported a size/RAM/perf figure: those figures from a shared incremental build are not
   trustworthy (concurrent builds of one target have corrupted archive members and broken the
   link in untouched files). Read nRF52 RAM from the static figure: its linker "RAM" line always
   shows about 99% because it counts the heap reservation.
   Skip it for a wave that touched no shared build target and claims no such numbers.
8. **Real-surface checks**, serialized: the wave's acceptance check on the browser, board or real
   service (§2), unless the wave was itself the single-agent hardware wave of §1.1. A patch to a
   network, OTA or protocol path gets one smoke run on a bench node or the real service before the
   commit.

An error surfacing mid-wave from a file a sibling hasn't finished touching is not a regression —
treat it as unconfirmed until every agent has returned, then re-run clean.

## 5. Verify, then commit — orchestrator only

This is the single commit point for a wave; §4 ends by handing off here. Global CLAUDE.md already
bans trusting a self-report and `git add -A`. At wave scale that means:

- Read `git diff` / `git show` on the exact files the agent touched — not its narrative.
- Re-run the verification yourself (the scoped checks of §4 step 3; the full suite per step 6 or
  the sweep gate), and spot-check its sharpest behavioral claim directly
  (curl the endpoint, grep the cited line, run that one test).
- Re-check `git status` / `git log` immediately before **each** commit, not once at the start, and
  compare the staged list with the wave's file sets and the wave-start snapshot (§1.1).
- Commit per wave, explicit paths, diff actually viewed before staging — a verification you said
  you'd do must actually happen, especially for anything headed to production.

This has caught a wire-protocol field mismatch that would have shipped and contradictory claims
between two agents' summaries, and correctly separated a real regression from an in-flight sibling's
transient fallout.

## 6. Write the campaign state down, per wave

A multi-wave campaign outlives the orchestrator's context — one recent campaign compacted four
times mid-flight. The wave map, the ownership table, what closed and what is still open survive a
compaction only if they are on disk.

- After **every** wave, before dispatching the next one: update the campaign's own status
  documents — the plan, the backlog, whichever chart the operator reads. Not at session end.
- Grep the finding or item ID across the docs before updating: a status tracked in two places (an
  inline status box _and_ a summary table) goes stale in the one you didn't think of.
- Treat those documents as the resume point: a fresh context should be able to reconstruct the
  wave plan from them without re-reading the transcript. That is what makes compacting at each wave
  boundary (§3.1) safe — if the docs can't carry the next wave, fix the docs.
- **Keep the current state short and archive finished waves.** The next wave, the open questions
  and the resume steps live in their own short file, about one screen. When a wave closes, move its
  details to an archive doc in the same update and leave one line: the outcome and a pointer. Look
  things up in the archive through a `scout` (§3.1). One campaign plan grew to 97 KB and was read
  53 times. Estimated saving: about 1–2% (the owner's estimate, not measured).

## Failure handling

- **Agent killed or self-blocked** → `git status` first to establish what it actually changed, clear
  the blocker, then resume _that_ agent via `SendMessage` with a recap of its brief and current
  state. Never spawn a replacement for resumable work — forking risks duplicate or conflicting
  output, and a respawn re-reads cold everything the original already holds warm in cache. This is
  also the recovery path when a sibling damaged an agent's work: message the victim with what
  happened and that it was not at fault. The one exception is an advisor rework list: that work
  is finished, not interrupted, and goes to a fresh implementer at high, or stays with you when
  it is tiny or the wave's second rework list (§2).
- **HEAD moved unexpectedly** (commits appear/vanish, a rebase happened under you) → stop and ask
  the user; don't rebase, force-resolve, or guess which state is authoritative. Up to 7 concurrent
  sessions on one checkout have been observed, so when a shared tree is plausible, brief read agents
  as "AUDIT ONLY — do not edit/create/delete any file".

## Composes with

`fable-review` — a review campaign is these mechanics plus its finder fan-out and adversarial
verification; the advisor gate itself is §4 step 4 and applies to every behavioral wave, campaign
or not. The `scout` and `implementer` dispatch tiers are defined in `~/.claude/agents/`.
