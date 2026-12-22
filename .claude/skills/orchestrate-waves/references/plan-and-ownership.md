# Plan and file ownership (§0, §1, §1.1)

Part of the `orchestrate-waves` skill. Section numbers (§) are shared by all its files; the map is in
`../SKILL.md`.

## 0. Plan for approval

Unless the user already said "just implement", present the plan before dispatching anything. It
always carries: the waves, the file-ownership table, model + effort per agent (§2 table), an
estimated cost and wall-clock per wave, and the open questions ("ask me anything"). The user asks
for this every time; making it standard saves a round trip.

**Plan critic before you present it**, for any campaign with 3+ waves or 4+ parallel writers: a
fresh `general-purpose` agent, `model: "opus"`, `effort: "medium"`, that did not write the plan,
gets the plan and this checklist and returns the holes it finds:

- machine capacity: RAM, CPU and disk for every heavy process that runs at the same time (§1.1)
- the usage-limit budget of the fan-out (agents × expected minutes)
- the file-ownership table, including files no row owns
- one observable acceptance check per wave on the surface it touches (§2)
- the platform, board or receiver matrix the change must hold on
- UX for UI waves, and every outward-facing effect

Fix the plan, then present it with the critic's points and what you changed. All six independent
plan reviews on record (2026-11/12) changed the plan, and the costliest failures were visible before
dispatch: 11 compiling worktrees on one machine, an 18-agent fan-out against the usage allowance, a
plan the user rejected as "exactly what I don't want".

**Name the permission prompts in the plan.** List the commands the campaign will need that prompt
(commit, merge, push to the campaign branch, a flash) so the user can pre-allow them at approval.
A `git commit` or `git merge` left on an unanswered prompt stalled campaigns four times, about 2 h
each.

## 1. Map file ownership, then classify

**Slice waves building blocks first, features second.** Before cutting feature waves, list the
building blocks the features share (filters, detectors, AGCs, formatters, constants, parsers,
API clients). Find each one's existing implementations, then consolidate them into one shared
module in an early wave. Later waves only _use_ those modules. If a campaign cuts by feature
(one wave builds APRS end to end, the next DV end to end), every wave rebuilds the missing pieces
locally. That is how one repo ended up with four copies of a biquad and four AGCs with four level
targets (sdr, 2026-11-17).

Before spawning anything, list every file each planned task will touch.

| Task                                                   | Dispatch                                                                        |
| ------------------------------------------------------ | ------------------------------------------------------------------------------- |
| Read-only (`Explore`, `scout`, audit, finder)          | Unlimited parallelism, always — never conflicts                                 |
| Writer, file set disjoint from every concurrent writer | Parallel                                                                        |
| Writer sharing a file with a concurrent writer         | Carve out the hotspot (below) — else serialize (run, finish, commit, then next) |

One shared file is enough to corrupt a wave; "mostly disjoint" is not disjoint. If unsure whether
two briefs overlap, grep the module/component name across both before deciding — don't guess.

**Dispatch a wave as one message with multiple Agent calls.** Separate messages run sequentially
and silently cost you the parallelism you just planned.

**Hotspot carve-out** turns most serialize cases into parallel ones: when the only overlap is an
integration file (registry, router, `__init__.py`, exports, config), assign that file to _no_
agent. Agents write their disjoint modules; the orchestrator applies the few-line integration
edits itself at the gate. Zero isolation cost, nothing to clobber.

**Shared-module requests use the same carve-out.** Sometimes an agent needs code that lives in a
file it does not own: an unexported constant, a helper in a sibling's file, or a function in a
read-only module. It must not copy that code. It files a **shared-module request** in its report:
what it needs, where the code lives, and the signature it would use. Meanwhile it imports the
existing symbol if it can, or writes a single clearly marked `TODO(shared-module)` call site, never
a second implementation. At the gate the orchestrator extracts or exports the code into one shared
module and points every caller at it. A copy made to stay inside the file set is a defect, not a
shortcut.

**No agent-created worktrees, no `isolation: "worktree"`.** Deep overlap that a carve-out can't fix
means serialize or re-slice the tasks (an agent-made worktree off stale `main` has already caused a
real incident). If a worktree is genuinely required — a parallel PR branch — the orchestrator
creates it: pin it to the exact SHA (`git worktree add -b <x> /abs/path <HEAD-SHA>`; auto-created
worktrees have resolved to an upstream merge-base ~40 commits stale), copy in any gitignored
tooling the agent needs (`.claude/` is absent in a fresh worktree), and copy edits to those files
back by hand afterwards.

**Size briefs evenly.** The wave gate waits for the slowest agent, so wall-clock per wave equals
the longest brief — split anything whose file count or change surface is far above the others'.
Target ≤ ~25 min per implementer brief: the p90 over two weeks was 27 min, the worst 110 min and
$38 — every outlier was a brief that should have been two.

### 1.1 Shared resources are ownership too

Disjoint source files do not make two agents independent. Before dispatch, list what the wave's
verification commands touch besides source — the build tree, the test runner, any device, port,
license or rate-limited API they invoke — and give each slot to at most one agent, or keep it for
the gate:

| Shared resource                                                                   | Rule                                                                                                                                 |
| --------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------ |
| Incremental build tree (`.pio/build/<env>`, `target/`, a bundler cache)           | One build target per writer. Concurrent builds of the same target corrupt archive members and emit linker errors in untouched files. |
| Test runner sharing one env, DB, or port (`pio test -e native`, a single test DB) | Writers run only their own suite (`-f <own suite>`, `-k`, one spec file). The whole-env run belongs to the gate.                     |
| Physical device, serial port, single-client console, fixed localhost port         | Exclusive and serialized: a gate step, or a single-agent wave with no concurrent writers — never inside a multi-writer wave.         |

**When the scarce resource runs out, it caps the wave, not the rule.** More writers than build
targets or test slots means: split the wave, or give the excess writers a verification that needs
no slot (compile-only, a host-level unit test) and move their env run to the gate. Never two
writers on one slot.

**Cap heavy processes and RAM, not the number of writers.** Count what runs at once: compilers
per target, model checkers and solvers (TLC, ESBMC, Kani), container builds, test binaries and
their RAM. Eight writers on disjoint files ran fine; eight writers that each started a build plus
TLC/ESBMC ran the Mac out of RAM twice, and 11 compiling worktrees reached load 21 and a 146 GB
target directory. Defaults: at most 3 concurrent compiles or what RAM allows (a lock-serialized
build counts as one), one model checker or solver at a time and only when the user asked for it, and every fail-before or mutation run under `timeout` or in a
memory-capped container (a host OOM crash came from exactly such a run).

**Other Claude sessions are writers too.** At wave start, write `git rev-parse HEAD` and
`git status --short` into the campaign doc. Before each commit, compare the staged list with the
wave's file sets and that snapshot. A file no row of this wave owns stays unstaged and is reported,
never committed on another session's behalf. Foreign files reached our commits in 7+ sessions of
one repo.

Put the consequence in the brief as well: **a build or test failure in a file outside your
exclusive set is a shared-resource race until proven otherwise** — look for a concurrent build
(`pgrep -fl <builder>`, a lock file), clean that target, rebuild once, and report it; never "fix"
your own correct code to chase it.
