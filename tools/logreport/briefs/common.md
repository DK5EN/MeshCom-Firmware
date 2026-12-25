> Template. Fill the placeholders before use: `<repo>`, `<scratch>` (= `$S`), `<run-id>`, `<run-dir>`
> (`~/meshlog/reports/<run-id>`), `<logs>`, `<node>`, `<date>`, `<capture-span>`. Keep the rules and bans.

# Common brief - MeshCom log analysis <date> (wave 1)

Repo (read-only for you): <repo> (branch <branch>, HEAD <commit>)
Scratchpad root ($S): <scratch>

## Inputs

- `$S/norm/<node>.log` - one per node, <capture-span>. State here per node: hardware, recorder, line prefix
  (logger wall clock or none) and whether it belongs to the same mesh. Never correlate logs of different
  meshes. NEVER read a log whole; grep/stream (`LC_ALL=C grep -a` for CR-stripped terminal captures).
- `[LOG]` lines carry the node's own clock `HH:MM:SS`, which may differ from the logger clock: report such
  offsets, do not "fix" them silently.
- Flags active: <flags, e.g. `--setlog on`, `--loradebug on`, `[NBR]` lines>.
- Firmware per node: <version and build; "unknown" if there is no boot block, then infer and mark "inferred">.
- Wave-0 outputs (may still be in progress when you start; do not depend on them):
  `$S/base/analysis_<node>.txt` (tools/loganalyse.sh), `$S/base/berg/berg.json|berg.md` (tools/berglog.py).
- Callsign lists: `$S/master/calls_<node>.txt`; master data will land in `$S/master/master.tsv`.

## Grammar and code references (read by line range, grep first)

- Log lines: `docs/log-format.md` (new `~1` format); `[LOG]` line formats of the old form:
  `~/.claude/skills/logauswertung/references/setlog-lines.md` (authoritative: `src/setlog_lines.h`).
  Multi-node correlation: `.../references/berglog-captures.md`.
- TX pool: `src/txring_functions.cpp`, `src/txring_ttl.h` (TTL per priority), `MAX_RING` and the TTL values in
  `src/configuration_global.h`. {CET} age gate: `src/cet_age.h`.
- CSMA age floor: `src/csma_timing.h`, `CSMA_AGE_*` in `src/configuration_global.h`.
- NBR markers: emit sites in `src/nbr_matrix.cpp` and `src/lora_functions.cpp`. Read the emit site before
  interpreting any marker.

## Rules (from the logauswertung skill - mandatory)

- Count events, not lines. Exclude `[LOG]` frames with `FCS:0000` (decoder bailout) from message stats.
  `[LOG]` receptions are printed BEFORE dedup/own-TX filtering: not accepted packets.
- A MessageID is unique only for ~4 h: never report "ID reuse" across >4 h gaps; key cross-node
  matching on (msg_id, time window <= 30 min).
- An unsent ring entry is not a loss until matched against `[NBR]|CANCEL` (overhear-cancel) and
  supersede/TTL markers. A dropped relay is only a LOSS if no other node delivered that msg_id.
- RSSI/SNR only means something for the last hop (direct neighbour).
- Heartbeat/HEY (prio 5, type 40) drops are the priority system working, not a fault.
- `[MC-STAT] qmax` is a since-boot latch. Percent tables must sum to 100 % +-0.5.
- OE1XAR-33 / OE1XAR-62 are the server time signal ({CET}), not nodes (OE vs DL server injection).
- Never print a bare HW number (map via `src/configuration_global.h` `//Hardware Types`).

## Hard bans

- Write ONLY inside your own output directory named in your brief. Never create/modify/delete
  anything in the repo or another agent's directory. No git commands at all.
- No pio, no serial ports, no network/MCP writes, no transmissions, no publishing.
- No `sleep` polling; long scripts run in background and you wait for the notification.
- Locate before reading: `grep -n` then a line range; no unbounded reads of files > 400 lines.
- Scripts: python3 stdlib, type hints, kept in `<your dir>/scripts/` so the result is reproducible.
  Run python with `-I`.

## Deliverables (in your directory)

1. `results.json` - machine-readable numbers: `{"nodes": {"<node>": {...}}, "network": {...}}`.
2. `findings.md` - English, terse: one section per sub-question, each finding = claim + number +
   evidence (log name + logger timestamp or line number, or source file:line) + verdict
   (OK / Beobachten / Handlungsbedarf) + positive/negative/neutral where asked. Separate "fact" from
   "inference". List suspected firmware bugs explicitly with the code site you read.
3. Final reply to the orchestrator: at most 15 lines - files written, top 5 findings with numbers,
   open questions, caveats. No narrative.
