# Console commands: how a line runs

Every `--command` (USB console, net console, phone, web GUI, remote management) ends in `commandAction()`. The
commands are rows of a table with one small function each.

## The way of a line

1. `commandAction(char*, int, bool)` cuts a line where a new command starts (a blank, `--` and a letter, or `680`,
   `811`, `390` on/off) and runs each part. A part of 100 characters or more in such a chain is refused.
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
| `src/commands/cmd_getset.cpp`   | `--getset <topic>`: settings as JSON for the phone app                                                          |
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

`python3 test/cmd_golden/rig.py check` (about 40 s, part of `test/golden/selftest.sh`) runs about 4,800 command lines through
the real code for ten board profiles and compares everything they do: output, phone replies, settings, saves, calls into
other modules. A change of behaviour shows up as a readable difference:

- not intended: fix the code
- intended: `rig.py record`, and the new transcript goes into the same commit

Searches in the source text (`test/support/command_source.h`, `test/golden/command_source.py`) are for what a run cannot
show, for example that only one place writes a value.

The rig stubs everything behind the command code, so it shows neither stack use, timing nor display effects. On the
bench only read-only commands compare two firmware versions (`tools/bench/cmd_readonly.txt`).

## Decisions

- Fork only for now. Later upstream changes to `command_functions.cpp` are ported into the handlers by hand.
- Not done: one command layer shared with remote management, and merging the two settings tables.
- A change of the command code must not raise the stack of the worst path: `--info` is the deepest reply, and the nRF52
  loop task has 4 KB.

## Known limits, left as they are

- `--button gpio N --button on` in one line uses the old pin until the restart.
- `--setgrc` without a number clears all groups, and the web page reports the wrong result for it.
- `--softser fixtemp/fixpegel/fixpegel2` look unused but serve a custom firmware. Leave them.
- Passwords travel in clear text on the node's own interfaces ([catalogue](08-defect-catalogue.md), accepted risks).
