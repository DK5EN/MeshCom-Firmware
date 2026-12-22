# Subagent briefs (§2)

Part of the `orchestrate-waves` skill. Section numbers (§) are shared by all its files; the map is in
`../SKILL.md`.

## 2. Brief every subagent — restate this list every time

Never rely on a subagent rediscovering these from project memory or a prior session.

- **Exclusive file set**, stated explicitly — never touch anything outside it. Lint/type/CI config
  files are read-only unless the brief is specifically about them.
- **Never create, stub, or delete a file at a path another agent owns.** If a sibling's header or
  module is missing, report that and stop — verifying the missing dependency is the deliverable,
  not working around it. One agent stubbed a sibling's unwritten header, built against it, then
  `rm`'d it to clean up, destroying the real file that had landed in between: both file sets were
  correct, and the damage was at a third path neither owned.
- **No git commands** (add/commit/push/checkout/stash/restore/reset) and no self-created worktrees —
  the orchestrator owns all git. A stray `git restore` on a shared tree has wiped two agents'
  uncommitted work in one incident.
- **No whole-repo formatters** — scope formatting to touched files, or defer to a cleanup wave.
- **Name every irreversible or outward-facing action that is banned** — transmitting on a live
  network, publishing, pushing, sending mail, writing to production. Scope-of-files is not
  scope-of-effects, and a wave that drives real hardware or a live service can reach the outside
  world without editing a single file it doesn't own.
- **Name the expensive tools that are banned** unless the brief is about them: model checkers and
  solvers (TLC, ESBMC, Kani), soaks, board or bench runs, full-workspace builds. "No TLC with 2 GB
  and ESBMC, I said it only runs when I ask for it" was the user's answer to a wave that started
  them in every writer.
- **Tests must not reach real hosts.** A brief that tests SSH, network or deploy code requires a
  fake client on `PATH`, a temp `HOME`, and loopback or closed-port endpoints. One `cargo test` ran
  a root collector on a production host over SSH.
- **Acceptance checks, one of them on the real surface.** List the observable checks the advisor
  will judge against. At least one per wave runs on the surface the wave touches (a browser at the
  stated widths with a fresh cache, a board, the real service, real input data), scoped to what the
  wave changed, not a full-screen sweep (the user rejected a per-wave check of the whole screen),
  and run by someone other than the builder: the orchestrator at the gate, or a verifier. UI, wiring and real-service bugs are the
  largest class that reached the user after green gates ("the waves measured the contract, not the
  screen").
- **The writer runs the gate's cheap checks on its own files** before reporting: the size check if
  the repo has one, the formatter check, strict lint (`clippy -D warnings`, ruff, eslint), and a
  grep for every caller of a signature it changed. In a sample of 324 advisor rework items, 32%
  were things such a check would have caught, each costing a full review round.
- **Line limits belong to the user.** A file over the repo's limit is split along a module
  boundary. Trimming comments, moving tests into a folder with a higher limit, or annex files to
  land under the line are not splits. Nobody, the orchestrator included, edits the limits, the line
  counter or the allowlist without the user's OK; one orchestrator raised a limit by 100 lines and
  edited the counter itself. The size check must run without the build container, so writers can
  run it; a repo with a duplicate-code check keeps an allowlist for intended copies (for example a
  firmware copy kept honest by a parity test).
- **Out-of-scope bugs are still in scope** — fix if trivial, escalate explicitly if not; never
  silently patch, never silently ignore.
- **Reuse before write; never copy to stay inside the file set.** Before writing a helper, constant,
  filter, formatter or parser, grep for an existing one and say in the report what was found and
  reused. If the needed code sits outside the exclusive set, file a shared-module request (§1)
  instead of duplicating it. Name the project's shared-module locations in the brief (for
  example from the repo's engineering policy).
- **A bug fix ships with a regression test** that fails before the fix and passes after — name it
  in the brief, and require the before/after output in the report. The "before" is a real run
  against the unfixed code (write and run the test before the edit, or against a copy of the old
  file — no git stash), with its failing output pasted. No before-run means the item is reported as **unverified**, not fixed —
  and a test that still passes with the fix reverted proves nothing. In 24h of sessions
  (2026-10-12) three implementers reported "fixed" on tests that had no before-run or passed
  without the fix; all disclosed it, none had proven it.
- **Explicit verification commands scoped to the touched files** (targeted lint/typecheck, the
  relevant test file) to run before reporting done — the full suite runs once, at the gate, by the
  orchestrator. Plus an integrity check on anything it must _not_ have changed (for example, a
  `grep -c` on a pinned config rule, with the expected count stated).
- **Prove the change is in the artifact, not just that the build was green.** Ask at dispatch
  whether the touched code sits behind a feature flag, `#if` guard, plugin registry, or anything
  dead-code elimination can drop — if yes, exit code 0 proves nothing: a guard placed above the
  config include once compiled an entire file to nothing and passed the gate. Require a positive
  existence check — a string/symbol scan of the built artifact, a marker count asserted against an
  expected number, or a log line observed at runtime.
- **Reference paths, symbols, and line ranges — never paste file bodies.** Orchestrator output
  tokens cost ~5x its input and ~10x a Sonnet read; the agent reading the file itself is far
  cheaper. Do spend a sentence on conclusions that save the agent twenty exploratory calls ("the
  bug is in `handler.py:validate()`; the frontend sends camelCase").
- **Give exact signatures for the APIs the brief depends on, and compile before testing.** List the
  signatures the agent must call or implement, one line each, test helpers included; these are not
  file bodies. Add what the call needs to resolve: in Rust the `use` line for a trait and any Cargo
  feature; in C/C++ the header and any `#ifdef` guard around the declaration. A `scout` collects
  existing ones (§3.1), and the plan fixes a sibling's unwritten API before dispatch. Name a
  compile-only check of the agent's own crate or target to run before any test, covering test code
  when the brief writes tests. Rust: `cargo check -p <crate>`, plus `--tests`, because plain
  `cargo check` skips test code. PlatformIO: `pio test -e <native_env> --without-testing`, native
  envs only (a bare `pio test` flashes attached boards); its `0 test cases` and `[PASSED]` only mean
  it compiled. A one-target check does not replace the wave gate's build of every target. This
  targets API-guessing errors, and most compile errors were in test code (72 of 105 with a known
  target). Expected saving: under 1% of subagent turns. All compile fix
  loops together cost 2.6% of subagent turns and 1.7% of their output tokens across about 400
  subagent transcripts (measured 2026-11-07). Any saving on lookup calls was not measured.
- **Locate before reading: `grep -n`, then a line range.** No unbounded `Read` or `cat` on a file
  over ~400 lines; read `sed -n 'a,bp'` / `Read` with `offset`+`limit` around the hit. Whole-file
  views over 3k tokens were 37% of the file-view context re-sent across 24h of sessions
  (2026-10-10), and two-thirds of it sat in subagents, which re-send it on every later turn.
  Exception: a brief whose job is condensing that file — then read it in chunks.
- **No `sleep` polling.** Long commands run with `run_in_background: true` and wait for the
  completion notification; a wait-for-condition is one `Monitor` until-loop (§3).
- **Require a terse structured report, at most 15 lines**: files touched, gate result (the
  verification commands and their pass/fail line, not their full output), deviations from the
  brief, open questions. No narrative — every report stays in the orchestrator's context for the
  rest of the session and is re-read on every later turn.
