# Model and effort per agent (§2 table, §2.1)

Part of the `orchestrate-waves` skill. Section numbers (§) are shared by all its files; the map is in
`../SKILL.md`.

Model tier and effort are part of the dispatch decision. Use the named agents in
`~/.claude/agents/` (prices per MTok in/out, as of 2026-10):

| Work                                                         | Dispatch as                | Model and effort                                                     |
| ------------------------------------------------------------ | -------------------------- | -------------------------------------------------------------------- |
| Read-only recon: ownership maps, callers, greps, `ls` checks | `scout`                    | Haiku 5.5 ($0.10/$0.50), low (frontmatter default)                   |
| Read-and-condense: logs, transcripts, test output, big files | `scout`                    | Haiku 5.5, medium (pass `effort`)                                    |
| Implementation, every first dispatch                         | `implementer`              | Sonnet 5.5 ($2/$10), medium (frontmatter default)                    |
| Analysis writers: RCA, triage verdicts, evidence write-ups   | `implementer`              | Sonnet 5.5, high (pass `effort`) + evidence checklist in the brief   |
| Rework after an advisor rework list (§4 step 4)              | `implementer`, fresh agent | Sonnet 5.5, high (pass `effort`) — never an Opus override            |
| Review finders (fan-out)                                     | `general-purpose` + model  | Sonnet 5.5, medium                                                   |
| Review verifiers                                             | `general-purpose` + model  | Opus 5.5 ($4/$20), medium                                            |
| Advisor gate (§4 step 4)                                     | `general-purpose` + model  | Opus 5.5, medium — fresh agent, never the orchestrator's own context |
| Planning, reading wave diffs                                 | orchestrator (yourself)    | Opus 5.5, medium (session default)                                   |
| Hard debugging, a wave's second rework round                 | orchestrator (yourself)    | Opus 5.5, high (`/effort high`), back to medium afterwards           |
| Watching a board check, soak or capture                      | script or one `Monitor`    | no agent; a short evaluator afterwards (below)                       |
| Evaluating board, bench or soak data                         | `implementer`              | Sonnet 5.5, high (pass `effort`), raw data in, verdict with quotes   |

The two "orchestrator (yourself)" rows assume the session runs on Opus. **On a Sonnet
orchestrator they read "dispatch a fresh Opus agent at medium"** (§2.1 item 2), whatever
effort the row names for an Opus session — see §2.1; they are not a contradiction
with the rest of the table.

- **Every Agent call states model and effort explicitly.** `general-purpose` without a `model`
  inherits the session — over two weeks that ran finders on Opus/Fable at `max`. Frontmatter
  effort beats the user's wish unless the call passes `effort`: when the user names a model or
  effort ("Sonnet 5.5 medium"), pass it on every call of the wave. One campaign ignored exactly
  that request and ran every implementer at high.
- **Medium is the implementer's only first-dispatch effort for code.** There is no "this brief is
  hard → high" tier: a brief that feels too hard for Sonnet medium gets split, or you do it
  yourself. Never override the implementer to Opus (three such runs cost $42 and still took
  38–97 min).
- **Analysis writers are the exception: high on first dispatch.** Briefs whose output is a
  judgement over evidence (root-cause analyses, triage verdicts, "is this fixed upstream") failed
  at Sonnet medium: the Opus gate sent back 17 of 24 RCAs (2026-10-11) for wrong mechanisms,
  credited fixes that had been reverted, and wrong affected platforms; one Sonnet-high round then
  cleared 11 of 12. Code briefs had no such rate. Put the evidence checklist in the brief: every
  cited commit is still in the target branch and not reverted (`git branch --contains`,
  `git log --grep=Revert`), every tag/version named exists (`git tag -l`), every platform claim
  is checked per platform, and every "already fixed" claim names the commit and branch.
- **High is earned by a rework verdict.** When the advisor returns a rework list, dispatch a
  _fresh_ `implementer` with `effort: "high"`, briefed with the same exclusive file set, the
  advisor's rework items (as you verified them) and the original acceptance criteria. A resumed
  agent (`SendMessage`) keeps the effort it was spawned with, so rework is the one case where a
  new dispatch beats resuming. If that rework round comes back with a second rework list, take
  it yourself at `/effort high` instead of a third dispatch.
- **Tiny rework stays with you.** When the verified rework list is a few lines in total (about 10
  or fewer, no new test file), apply it yourself with its fail-before/pass-after test instead of
  dispatching: a fresh agent's cold read costs more than the fix. Say so in the wave report.
  Anything larger goes to the fresh high implementer above.
- **No Fable in the dispatch path.** Advisor, verifiers and finder bumps run on Opus 5.5 at
  medium. Opus reviewing a Sonnet implementer's diff is already the independent, higher-tier
  look the advisor gate needs.
- **Haiku 5.5 is ~20x cheaper than Sonnet 5.5 — default every read-only job to it**, especially
  anything whose raw output would otherwise land in the orchestrator's context (§3.1).
- **Never give Haiku a writer brief** (not yet re-tested on 5.5): small models under "make the
  linter pass" pressure weaken the config and report success anyway. Haiku is safe only where it
  writes nothing and its output is checkable at a glance. Mechanical repo-wide fixes → script
  them inline.
- **No agent waits for hours.** Board checks, soaks and long captures are watched by a script or
  one `Monitor` in the orchestrator; when the data is in, a short evaluator agent reads the raw data
  and returns the verdict. No agent waits past about 45 minutes; long thinking or DSP work is fine,
  waiting is not, and a brief that needs more waiting gets split.
  Board-check agents ran 4 to 44 h with up to 441k context, and 74 agents over 45 min spent 191
  agent-hours, mostly in sleep loops.
- **Re-derive hardware verdicts before you report them.** A board, bench or soak verdict reaches
  the user only after you checked it against the raw data (the log lines, the counts); check every
  pass and every not-judgeable verdict, not a sample. Relayed
  verdicts that the raw data contradicted ended with the user saying "you are telling lies".

### 2.1 Sonnet orchestrator

When the session itself runs on Sonnet (to halve the orchestrator's cache-read bill), the Opus
judgment moves out of the session into fresh Opus agents. Everything else in this skill applies
unchanged.

1. **Opus plans, Sonnet runs the waves.** Wave 0 is a fresh `general-purpose` agent,
   `model: "opus"`, `effort: "medium"`, that writes the campaign doc: decomposition into waves,
   the file-ownership table, acceptance criteria per wave, model and effort per agent. Sonnet
   executes from that doc and does not re-plan; a plan that no longer fits goes back to a fresh
   Opus planner with the doc and the reason.
2. **Fixed escalation triggers — not "if this feels hard".** Dispatch a fresh Opus
   `general-purpose` agent at medium, briefed with the evidence and the question, when:
   - a gate is red after one fix attempt, or
   - the advisor returns a second rework list for the same wave, or
   - the next step needs a root-cause judgment (why it fails, which commit caused it, whether it
     is already fixed upstream), or
   - a subagent's claim contradicts what the diff, the gate output or the artifact shows.

   Never escalate by switching the session's model or effort: that re-writes the whole context
   cache. A session that went a whole campaign without one escalation is a finding for the
   audit, not proof that nothing was hard.

3. **Advisor rework items go to the implementer as is.** An Opus orchestrator verifies the
   advisor's items before the rework dispatch (§4 step 4); a Sonnet orchestrator does not judge
   them. It passes the advisor's list unchanged to the fresh high implementer, tiny and should-fix
   items included (the exceptions of §2 and §4 step 4 that keep small rework with the orchestrator
   apply only to an Opus orchestrator), and the next
   advisor pass on the rework diff checks the result. An item the implementer disputes with
   evidence goes back to the advisor, not to Sonnet's own judgment.
4. **Reading wave diffs:** Sonnet does the mechanical checks of §4 and §5 itself (`ls`, gate,
   `git diff --stat`, the spot-check of the sharpest claim). Judging whether a diff is _correct_
   is the advisor's job, which already runs on Opus for every behavioral wave.
