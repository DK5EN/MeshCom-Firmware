# Console commands: how a line runs

Every `--command` (USB console, net console, phone, web GUI, remote management) ends in `commandAction()`. Since
CMD-TABLE-01 (2026-12) the commands are rows of a table with one small function each, no longer one if/else chain.

## The way of a line

1. `commandAll()` splits a line at `--` and calls `commandAction()` for each part.
2. `cmdRefusedByGate()`: refusals that come first (board LED pin, gateway without Ethernet, APRS weather call, production lock).
3. `cmdRunToggle()`: the on/off table `COMMAND_TOGGLES`. A switch is one row, no function.
4. `cmdFind()`: the command table. Families are searched in the order of `CMD_FAMILIES`; the first matching row wins.
5. The handler runs. It returns `CMD_DONE` (finished) or `CMD_TAIL` (go on to the reply).
6. `cmdReply()` sends what the handler asked for with a `want...` flag, or "wrong command".

A name that ends in a space (`"setalt "`) takes the rest of the line as its argument. A name without it (`"pos"`) matches
the word alone or followed by a space (`src/command_match.h`).

## Files

| File                            | Content                                                                                                         |
| ------------------------------- | --------------------------------------------------------------------------------------------------------------- |
| `src/command_functions.cpp`     | splitter, gates, dispatcher                                                                                     |
| `src/commands/cmd_table.h`      | the types: `CmdCtx`, `CmdRow`, `CmdEnd`                                                                         |
| `src/commands/cmd_common.h`     | includes and shared helpers for every command file                                                              |
| `src/commands/cmd_net.h`        | network headers, only for files that need an IP address type                                                    |
| `src/commands/cmd_toggles.cpp`  | the on/off table and what a switch does after saving                                                            |
| `src/commands/cmd_replies.cpp`  | `--info`, `--wx`, `--io` and the other replies, text and JSON for the phone                                     |
| `src/commands/cmd_shared.cpp`   | helpers of several families: refusals, `cmdNumber()`, pin checks                                                |
| `src/commands/cmd_<family>.cpp` | the commands: aprs, bench, display, help, io, manage, mesh, network, position, radio, sensors, services, system |

## Adding a command

1. An on/off switch: one row in `COMMAND_TOGGLES`.
2. Anything else: `static CmdEnd cmdName(CmdCtx &ctx)` in the family file and a row `{"name ", cmdName},` at its end.
   `cmdNumber(ctx, "name", &value)` reads a number and refuses anything else.
3. The help text in `cmd_help.cpp`.
4. A case in `test/cmd_golden/corpus/common.txt`, then `python3 test/cmd_golden/gen_corpus.py` and
   `python3 test/cmd_golden/rig.py record`. Read the difference in `test/cmd_golden/golden/` before committing it.

## Tests

`python3 test/cmd_golden/rig.py check` (about 40 s, part of `test/golden/selftest.sh`) runs 4,519 command lines through
the real code for ten board profiles and compares everything they do: output, phone replies, settings, saves, calls into
other modules. A change of behaviour shows up as a readable difference:

- not intended: fix the code
- intended: `rig.py record`, and the new transcript goes into the same commit

Searches in the source text (`test/support/command_source.h`, `test/golden/command_source.py`) are for what a run cannot
show, for example that only one place writes a value.
