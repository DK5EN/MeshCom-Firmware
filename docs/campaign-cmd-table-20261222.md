# CMD-TABLE-01: command table instead of one 8,800-line function

Status 2026-12-22: approved by the operator, including commits on `fork-dev` and flashing DK5EN-90, -14 and -92. Waves 0 to
2 done: rig, move, tests. Open: the longest functions (`replyInfo()`, help, update) and the bug list for the operator.

After a compaction, re-read `~/.claude/skills/orchestrate-waves/SKILL.md` and the reference for the next step.

## Goal

`commandAction()` in `src/command_functions.cpp` becomes a table of small handlers, one file per command family.
Tests run the commands instead of searching the source text. No command changes its behaviour.

## Operator decisions (2026-12-22)

1. Behaviour is frozen, odd replies included. Bugs are listed here and fixed in separate commits afterwards.
2. Fork only for now. Later upstream changes to this file are ported by hand.
3. No other session works on this tree. `mc5-format` is merged and a leftover.
4. Out of scope: CMD-UNIFY (shared layer with remote management) and merging the two settings tables.
5. Bench: DK5EN-90 (RAK4631), DK5EN-14 (T-Deck Plus), DK5EN-92 (T-Beam, instead of the Heltec V3), all on USB.
   DK5EN-98 is not touched.

## Baseline (HEAD `685e7861`, tree clean)

| What                                         | Value                                                              |
| -------------------------------------------- | ------------------------------------------------------------------ |
| `commandAction(char*, bool)`                 | lines 1436 to 10272, about 375 command checks, 241 `#if`           |
| Code size, Heltec V3                         | 41,926 bytes                                                       |
| Stack frame, Heltec V3                       | 1,680 bytes (`entry a1, 0x690`); nRF52 loop task stack is 4 KB     |
| Suites that read the source text             | about 25 suites, about 90 places; 40 in `test_command_setters`     |
| Python/JS checks that read the source text   | about 10 lints in `test/golden/`, 9 files in `tools/tests/`        |
| Host compile probe, Heltec V3 profile, clang | 11 missing headers, then 137 errors, mostly missing stub functions |
| Host link, Heltec V3                         | not tried yet; the object file has 444 undefined symbols           |
| Test lists in `test/golden/corpus/commands`  | 160 of 399 command names and 22 of 92 toggles are missing          |

## Target design

- `src/commands/cmd_table.h`: `CmdCtx` (command line, `ble` flag, matched row, which reply is due at the end) and
  `CmdRow { name, match kind, handler }`. Rows are `const` and stay in flash. Three match kinds, all from
  `command_match.h`: exact word, word with argument, bare word only.
- `src/commands/cmd_shared.{h,cpp}`: helpers that several families need (`cmdRefuse`, `cmdArgNotNumber`,
  `armAutoReboot`, `sendBleJsonRegister`, `applyRadioSettings`).
- `src/commands/cmd_<family>.cpp`: the handlers and one row array per family. Board `#if`s sit around a row and its
  handler, not inside the dispatcher.
- `src/commands/cmd_replies.cpp`: the block at the end of the function (info, position, weather, settings registers).
- `src/command_functions.cpp`: the two public `commandAction()` overloads, the splitter, the gates and the dispatcher.
  Public signatures do not change; the callers in 30 files stay untouched.
- Order, as today: `--` check, refusal gates, production lock, on/off toggles (`COMMAND_TOGGLES`), new table, remaining
  chain. The toggles stay in front: `--setlog on` must win over `--setlog <call>`.
- Commands that share a first word (kiss, beep, store, setnet, heap, airgap, theme, bl, lowpower, update) move together,
  the longer name first.
- `--help` keeps its own file. Its lines group several commands and their order is part of the frozen output, so the
  help text does not move into the rows. `help_parity_lint.py` keeps checking it against the table.

## Safety net

**Host transcripts are the proof.** A native rig compiles the real command code with stubs and runs a corpus through
it. Each line runs once as console and once as phone command, from a fresh state. The transcript is one ordered event
log per command: console text, raw serial text, phone replies, saves, calls into radio, network, display, reboot and
delay. It ends with every changed setting and every changed runtime variable.

- Recorded from the untouched code and committed first. Every wave reproduces them byte for byte. A changed transcript
  is a defect of the wave, never a reason to re-record.
- The rig can also build from `git show 685e7861:src/command_functions.cpp`. A case that turns out to be missing later
  is recorded from that build only.
- The corpus is generated from chain, toggles and table and fails when a command name has no case. Values: valid, both
  limits, outside, not a number, empty.
- Fixed for the recording: `-funsigned-char` as on the boards, build date, version, clock, heap figures.
- Profiles: Heltec V3, T-Beam, RAK4631, T-Deck Plus. INSTRUMENT builds only for the bench family.
- Not visible on the host: real stack, timing, display effects, the reduced `printf` of the nRF52.

**The bench is a smoke test, not the proof.** Two older captures of one node differed in 233 of 432 commands through
background output. Before wave 1 and after the last wave, each node answers a short list of commands that only read
(`--info`, `--pos`, `--lora`, `--io`, `--help` and similar) over USB. Every difference is explained. No setter, no
reboot, no transmission, so no settings restore is needed. The existing `script.txt` is not used: it holds `--dfu` and
commands that reboot the node, which also ends `--airgap`.

## Wave 0 result: the rig

`python3 test/cmd_golden/rig.py check` compiles the real command code for ten board profiles, runs 4,519 command lines
four times each (console and phone, all switches off and all on) and compares with `test/cmd_golden/golden/`. About
40 s, no `pio`, part of `test/golden/selftest.sh`.

| What                                     | Result                                                                                                                            |
| ---------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------- |
| Profiles                                 | Heltec V3, T-Beam, RAK4631, T-Deck Plus, T-Connect Pro, Wireless Paper, T114, plus INSTRUMENT for Heltec V3, RAK4631, T-Deck Plus |
| Command code run in at least one profile | 97% of the compiled lines; 65 lines are compiled in no profile                                                                    |
| Repeatability                            | identical over repeated runs; ASan and UBSan clean (Heltec V3, RAK4631, T-Deck Plus)                                              |
| Planted changes                          | 31 of 36 caught; of the 5 escapes one has no effect, four were exact limits, now covered by `corpus/limits.txt`                   |

Size before the campaign (`MC_AU_DEV_CHANNEL=1`, release build):

| Board       | Flash (bytes)              | Static RAM (bytes) |
| ----------- | -------------------------- | ------------------ |
| Heltec V3   | 1,949,713                  | 146,360            |
| T-Beam      | 2,007,805                  | 109,272            |
| RAK4631     | 763,380 (93.7% of 815,104) | 114,164            |
| T-Deck Plus | 2,606,289                  | 167,308            |

Bench "before": 35 read-only commands (`tools/bench/cmd_readonly.txt`) on DK5EN-90, -14 and -92, two runs each for the
noise level. The captures hold positions and the WiFi name, so they stay out of the repo.

## Changed plan

The chain turned out to be regular (369 blocks, plain local variables), so a script moves all command bodies word for
word in one step instead of agents retyping them family by family. A trial on a copy gave identical transcripts.

| Wave | Content                                                                                               |
| ---- | ----------------------------------------------------------------------------------------------------- |
| 0    | Rig, transcripts, sizes, bench "before" (done)                                                        |
| 1    | The move: table, dispatcher, 13 family files, replies, on/off table; lints and suites follow the code |
| 2    | Tests: source-text searches that the transcripts cover are removed, the others keep a stated reason   |
| 3    | Tidy: headers, long functions, leftovers; every board env, full gate, bench "after", final review     |
| 4    | Bugs: list to the operator first, then one commit and one regression test each                        |

## Wave 1 result: the move

`command_functions.cpp` went from 10,506 to 292 lines; 369 handlers in 13 family files, the longest 1,146 lines. All ten
profiles give identical transcripts. Structure and rules: `docs/architecture/14-command-table.md`.

| Board       | Flash before | Flash now | Difference | Static RAM |
| ----------- | ------------ | --------- | ---------- | ---------- |
| RAK4631     | 763,380      | 765,240   | +1,860     | unchanged  |
| Heltec V3   | 1,949,713    | 1,950,669 | +956       | unchanged  |
| T-Beam      | 2,007,805    | 2,008,317 | +512       | unchanged  |
| T-Deck Plus | 2,606,289    | 2,630,549 | +24,260    | unchanged  |

- RAK4631: 49,864 bytes stay free. More than the agreed 1 KB; accepted by the operator on 2026-12-22. It was 3,616 bytes
  before the match kind left the row, the number block became `cmdNumber()` and the IP headers moved to `cmd_net.h`.
- T-Deck Plus is built for speed, so the compiler copies more helpers into the small functions. The app partition is 21% full.
- Stack for `--info`, the deepest reply: Heltec V3 and T-Beam 1,680 to about 1,200 bytes, T-Deck Plus 1,664 to 1,440,
  RAK4631 1,432 to about 1,000. The review found the T-Deck above its old value first; the reply functions now keep their
  own frames.
- Independent review: approved. Its scripted comparison of all 369 old blocks covers every `#if` branch, also of boards
  outside the ten profiles.

- Gate: host gate green; its second stage was repeated after a fix to `tools/regression_select.py`, which ran no Unity
  suite for a change in `src/commands/`. All 38 board environments build (`esp32-external-radio` with a dummy address), and
  the INSTRUMENT builds of Heltec V3, RAK4631 and T-Deck Plus.
- Tests: the suites, lints and Python checks that searched the old chain now read the command code through one helper
  (`test/support/command_source.h`, `test/golden/command_source.py`). No case was dropped.
- Bench "after" on DK5EN-90, -14 and -92: all 35 read-only commands answer as before; what differs is live state (stations
  heard, clock, position) and log lines printed in between.

**Ownership.** A family writer owns `src/commands/cmd_<family>.cpp` and `test/test_cmd_<family>/`, nothing else. The
orchestrator owns `src/command_functions.cpp` (removing moved commands), `platformio.ini`, the rig, the transcripts and
every test shared by several families. Wave 1a creates all family files empty and registered, and one native environment
that picks up `src/commands/` and `test_cmd_*`, so a writer can test at once.

**Tests move with their command.** Wave 0b writes the table "test or lint, family, wave, owner" for all files that read
the source text (26 suites, 9 files in `tools/tests/`, the lints in `test/golden/`). No command moves before its row
exists. Lints read chain, rows and toggles through one shared Python reader, so none goes blind silently.

**Models.** Writers Sonnet at medium, rework Sonnet at high, one independent reviewer per wave Opus at medium.

**Gate per wave.** Transcripts identical, `tools/regression.sh --changed`, plus builds the runner does not have:
`t_deck_plus` and one INSTRUMENT build each for ESP32 and nRF52. Then one commit on `fork-dev`. No push.

## Acceptance

- Transcripts identical in every profile, and the rig catches at least 10 changes planted in the old code.
- Bench "before" and "after": every difference explained.
- `commandAction()` under 200 lines. Family files of about 1,000 lines at most.
- Flash and static RAM of Heltec V3, T-Beam, RAK4631 and T-Deck Plus against the wave 0 figures, same flags. Target: no
  growth. More than 1 KB flash on the RAK4631 goes to the operator before the commit.
- Stack of splitter, dispatcher and handler together at most half of today's for a simple command, and not above today's
  for any command.
- Source-text searches of command code only where a listed reason exists (for example a rule "never do X anywhere").
- Every board environment builds; `tools/regression.sh --stage 1,2` is green.

## Risks

| Risk                                                                                   | Answer                                                                                                  |
| -------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------- |
| The table is asked before the chain, so a moved row can take input from an older check | Script checks every row against every remaining check, both directions; the corpus holds each such pair |
| `return` and "set a flag and run on" end differently (phone reply, "wrong command")    | The handler result names the ending; transcripts contain phone replies                                  |
| Handler plus dispatcher need more stack than one function                              | Measured per wave with `-fstack-usage`, worst path, not only the frame                                  |
| Rig passes because a stub hides a difference                                           | Planted changes in wave 0; uncovered lines are listed with `tools/coverage_native.sh`                   |
| Bench run changes settings, sends or cuts the link                                     | Only commands that read; identity guard before every run                                                |

## Bugs found (not fixed in this campaign's moving waves)

| ID   | Finding                                                                                                                                                                 | Status                   |
| ---- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------ |
| CT-1 | The splitter cuts at every `--`, so a value that contains `--` (a password) becomes two commands                                                                        | read in code, not tested |
| CT-2 | In a chained line a command of 100 characters or more is dropped (reply "wrong command"); as last command it is cut silently                                            | read in code, not tested |
| CT-3 | `--regex`, `--utcoff`, `--settime`, `--maxv`, `--setgrc`, `--extudpip`, `--softser send` without an argument read behind the end of the line, into uninitialised memory | seen in the rig          |
| CT-4 | T5 e-paper: the radio test screen sends a raw `Hello World!` frame, also when leaving the screen in receive mode (`src/t5-epaper/peri_lora.cpp`, `ui.cpp`)              | read in the source       |

The list C-01 to C-12 in `docs/rm-gui/unification/command-unification-concept.md` was checked against the code on
2026-12-23. The operator decided every open point the same day. Fixes on branch `log-format`:

| Item                   | Decision                                                                                                                                                                                                                                                                                                         | State             |
| ---------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ----------------- |
| TXP-SX127-01           | T-Beam, T-LoRa V2.1, RA-01: at most 17 dBm. A stored 18 or 19 restarted the node forever; 18 to 22 become 17, also from a config backup                                                                                                                                                                          | fixed             |
| TXP-SX127-02           | Operator 2026-12-25, replaces the limit of 17: SX127x boards take 2..17 and 20 dBm, 18 and 19 are refused, default 20 again (RA-01 10, Heltec V2 at most 15). Stored 18 or 19 becomes 17, below 2 becomes 2. T-Beam DK5EN-92, received by a Heltec V3: 2 dBm -57, 17 dBm -44 (one packet), 20 dBm -42 dBm median | fixed             |
| TXP-MIN-01             | No board accepts less than 1 dBm; a stored or imported -9..0 becomes 1                                                                                                                                                                                                                                           | fixed             |
| N-01, MCP-ADDR-01      | `{MCP}`: first 5 password characters in order, only on addressed nodes. "ON" switches off: stays                                                                                                                                                                                                                 | fixed             |
| CT-1, CMD-SPLIT-01     | A line is cut only at a blank, `--` and a letter (or `680`, `811`, `390` on/off); the web interface accepts values with `--`                                                                                                                                                                                     | fixed             |
| CT-2, CMD-SPLIT-02     | The limit of 99 characters per command in a chained line stays; longer ones are refused with a message                                                                                                                                                                                                           | fixed             |
| CT-3                   | The command buffer is cleared before every command                                                                                                                                                                                                                                                               | fixed             |
| CT-4                   | T5 e-paper: opening the test screen sends nothing, leaving it switches back to receive                                                                                                                                                                                                                           | fixed             |
| C-03                   | `--bme off` and `--bmp off` also switch the BMP390 off, as the help text says                                                                                                                                                                                                                                    | comment corrected |
| C-04, CMD-SECRET-01    | Clear-text passwords on the node's own interfaces ([catalogue](architecture/08-defect-catalogue.md))                                                                                                                                                                                                             | risk accepted     |
| C-05                   | `--button gpio N --button on` in one line uses the old pin until the restart                                                                                                                                                                                                                                     | stays             |
| C-06                   | `--softser fixtemp/fixpegel/fixpegel2`: used by a custom firmware, not to be touched                                                                                                                                                                                                                             | stays             |
| C-08                   | `--setgrc` without a number clears all groups, and the web page reports the wrong result for it                                                                                                                                                                                                                  | stays             |
| C-09                   | `--setublox`, `--setl76k`: only on/off, everything else is refused                                                                                                                                                                                                                                               | fixed             |
| C-10, EXT-04           | `--extudpip`: checked before it is stored, a refused target keeps the working one                                                                                                                                                                                                                                | fixed             |
| OW-PIN-01              | RAK: OneWire pins above 7 survive a restart, except pins of the radio; a new node starts with the pin of the board                                                                                                                                                                                               | fixed             |
| C-01, C-02, C-07, C-11 | Already fixed earlier (`3b5107c1`, `e4edffc8`, `4809fb6e`)                                                                                                                                                                                                                                                       | closed            |
| C-12                   | The third TX power range is only a fallback for host tests                                                                                                                                                                                                                                                       | no defect         |
