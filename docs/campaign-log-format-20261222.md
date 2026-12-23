# LOG-FORMAT-01: one structured log format, less flash

Status 2026-12-23: waves 0 to 3 done on branch `log-format` (every log line converted). Wave 5
(bench run) done on DK5EN-90, -14 and -92. Next: wave 4 (MCProxy).

## Operator decisions (2026-12-22)

1. Only log and debug lines. Command answers stay as they are.
2. The firmware writes the new format only. No switch back to the old one.
3. Fork only.
4. Readers to keep working: MCProxy with its web interface, the net console logger on rpizero, our own log tools.
5. What hurts most: flash use and no clear structure.
6. A document in `docs/` explains the old and the new log and how to read both, so that other projects can build on it.

## Measured (RAK4631, `ebe1434d`)

Log text in the image: 624 texts, 22,813 bytes. Trial compile with 902 log calls rewritten by script (sum of the object
files, so the linked image will save somewhat less):

| Variant                                       | Saves  |
| --------------------------------------------- | ------ |
| all these calls removed (upper limit)         | 44,622 |
| numbers instead of text, table on the reader  | 26,261 |
| short readable names and values (recommended) | 17,224 |

## Format

`~1 <uptime> <number> <level> <area>.<event> name=value name=value`

    ~1 3812.407 5121 I gw.rx kind=CET len=55
    ~1 3812.655 5122 W rx.drop why=crc rssi=-118 snr=-9 len=61

- `~1` at the start of the line is marker and format version. No old line starts like this.
- Uptime in seconds; it never jumps. A `sys.clock` line gives the wall clock at boot, after each clock change and hourly.
- The running number shows lost lines: a switched-off line takes no number, a line lost on its way out does. Level: E error, W warning, I event, D debug.
- No semicolons (`printfdeb()` removes them). Text with spaces stands in quotes, always as the last value.
- Each line leaves the node in one write and starts at the beginning of a line. Only `\n` ends a line.
- All events stand in one list in the source; the document and the reader's table are generated from it.

## Waves

| Wave | Content                                                                                                   |
| ---- | --------------------------------------------------------------------------------------------------------- |
| 0    | Event list, every old line sorted: keep, merge, drop. Old recordings as test data. Operator sees the list |
| 1    | Reader for old and new (Python), all our log tools on it, firmware unchanged                              |
| 2    | `docs/log-format.md`: old, new, how to tell them apart, example files for other projects                  |
| 3    | Firmware switches in one step, on a separate branch until all areas are done                              |
| 4    | MCProxy and its web interface, in their own repos, before the first release with the new format           |
| 5    | Size per board, bench run, soak with the logger on rpizero                                                |

## Wave 0 result: every old line sorted

2,272 log calls: 587 keep, 960 merge, 485 remove, 240 no log line. 199 events, 18 of them bench only. The operator approved
the removals on 2026-12-23. Lists: `log-format-removals.md`, `log-format-sorting.tsv` (binding for wave 3).

Trial compile for the RAK4631 with these verdicts: about 19 KB saved, 4.5 KB of it by removals. It covered about two
thirds of the calls, with placeholder value names; the finished image decides.

To carry into wave 3:

- `relay.queue` states the reason when a packet is not relayed; the separate reason lines are removed.
- No secret in any line: no password, key or PIN in any event. Key presses without the character, no WiFi password, no
  remote-switch password, no pairing code (`ble.passkey` carries no value; `--info` shows the PIN). The text of a remote
  switch message (`{MCP}...`) is masked by the firmware.
- One call that prints success or failure becomes two events (`L0272`: `au.state` and `au.fail`).
- `sys.boot` carries `loopstack_words` (`gwguard.py`); `ring.stop` carries `msg` (`own_echo_bench.py`).
- One line per packet and outcome: tighten `rx.state` and `radio.state`.
- Check old recordings for secrets before one becomes test data or an example.

Contracts the readers rely on ([log-format.md](log-format.md) has the reader's side):

- The uptime comes from a 64 bit counter. Uptime, running number and output happen under one lock.
- `ms=` is not written where it equals the uptime. `events.tsv` lists no `ms`; a duration or another point in time has its
  own name (`took_ms`, `at_ms`, `dur_s`).
- A line has at most 600 bytes including its end. The firmware shortens the last quoted text to fit and always closes the
  quote; a shortened text ends with `...`. Lists and hex are never cut.
- An unquoted value never holds blanks, control characters or a double quote at its start; the writer replaces each with
  `_`. An empty value is written as `name=`.
- In quotes, control characters and U+2028, U+2029 are written as `\xNN` for every UTF-8 byte.
- The core events (column `core` in `events.tsv`) fall under the promise of stability; every other event may change with a
  firmware release.

## Wave 1: the reader (`tools/meshlog/`)

One Python package reads both formats and returns the same events. Nothing else parses log lines afterwards.

| File            | Content                                                                                         |
| --------------- | ----------------------------------------------------------------------------------------------- |
| `events.tsv`    | the event list: event, level, gate, values, meaning, core. Source for reader, document and lint |
| `old_lines.tsv` | old line pattern, event, fixed values, names of the captured values                             |
| `reader.py`     | `parse_line()`, `read_log()`; decides per line whether it is old, new or no log line            |
| `writer.py`     | event to new line; `python3 -m tools.meshlog convert OLD NEW` rewrites an old recording         |

Line grammar, version 1:

- `~1 SP uptime SP number SP level SP area.event *(SP name=value)`; uptime `seconds.milliseconds`, number 0 to 65535, wraps.
- A host timestamp in front of `~1` is allowed; it belongs to the recorder, not to the line.
- A value has no space, or it is the last one and stands in double quotes; inside: `\"`, `\\` and `\xNN` for the UTF-8
  bytes of control characters.
- An unknown event or name is no error: the reader returns it as it is. An unknown version (`~2`) is reported, not guessed.
- A cut line is returned as broken with its raw text, never dropped silently.

Proof per tool: the report from an old recording equals the report from the same recording converted to the new format, and
equals the report before the tool was changed.

About 85 scripts in `tools/` search for log lines, not 15. They fall into three groups:

| Group                                                                                                                                                                                                    | What happens                                                                         |
| -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------ |
| In use on recordings: `loganalyse.sh`, `berglog.py`, `soakstatus.py`, `nbrlog.py`, `serial_monitor.py`, `logharvest.py`, `traceharvest.py`, `lora_corpus/parse.py`, `gwbench/gwanalyze.py`, `logreport/` | read through `tools/meshlog`, proof as above                                         |
| Live on the bench: harnesses and checks in `tools/bench/` that `bench_suite.py` or a bench test runs                                                                                                     | read through `tools/meshlog`, proof with their own tests and one bench run in wave 5 |
| Finished one-off experiments (`tools/bench/experiments/` and similar)                                                                                                                                    | stay as they are, they read old recordings only; a note in their directory says so   |

**What the firmware must send (wave 3).** The translation invents no measured value: an event that lacks one its old line
had is left out and counted. Packets always carry `len`, `hop`, `srv`, `track` and `mesh`; `gw.keep` says that the keep-alive was queued, not that it was delivered; a failure is `gw.fail`.

Order: 1a reader and event list (done); 1b translation back; 1c tools; 1d advisor, then the gate.

**Translation back (1b).** `tools/meshlog/classic.py` turns a new line into the old line or lines with the same content.
Existing tools keep their old patterns and get one change at their input, so 85 scripts need no rewrite. New tools use the
events. Old lines pass through unchanged. Proof: a tool's report from an old recording equals its report from the recording
that was converted to the new format and translated back.

Consequence for wave 3: an event that a tool needs must carry every value its old line had.

The translation never writes a character that ends a line. It takes the old `t=`, `ts=` and `;ms;` stamps from the uptime,
takes the node time before the first `sys.clock` from a dated recorder stamp (else `00:00:00`), leaves out and counts an event
that lacks a reading its old line had (only a missing `ferr` or `slot` becomes 0), and reports events without an old line in one line on stderr. The tools need
Python 3.11.

## Wave 1a result

- `tools/meshlog/`: 201 events (the sorting list plus `sys.clock` and `tx.pkt`), 304 tests.
- Four long recordings of DK5EN-98 (579,135 events) converted to the new format: events and values identical.
- The converted recordings are about 29 % larger (52 to 67 MB): named values cost space on the wire and on disk. Wave 3
  gets it back: 485 calls go, one line per packet, and `ms` goes where the uptime at the start of the line says the same
  (the converter does that now, see below).

## Wave 1b result: translation back

- `loganalyse.sh` gives the same report for the four long recordings and for their converted versions; only the second in the
  node time can differ, because the conversion has to estimate the uptime. `nbrlog.py`, `traceharvest.py` and
  `logharvest.py` give identical results on one of them, `soakstatus.py` too (it found no test messages there).
- `berglog.py` differs in one count: it did not know the current wording of the server heartbeat line, the translation does.
- The heap figures of `reclaim_eval.py` and `berglog.py` change for some old recordings: both misread or skipped heap
  lines before (the form with blanks instead of `;`).
- Wave 3 has to look at: `sys.heap` comes back in the ESP32 form, `loganalyse.sh` tells nRF52 by the old form (use
  `sys.boot`); one new event that replaces two old lines comes back as one of them (`rx.drop why=crc`, `ring.stop why=ack`).

Old recordings with a lone carriage return inside a line now give lower line totals in some tools, because only the line feed
ends a line; the findings stay the same.

## Wave 1c and wave 2 result: tools connected, public document written

- `docs/log-format.md` explains old and new log, with two small readers (Python, JavaScript) that the tests run;
  `docs/log-format-events.md` is generated (`python3 -m tools.meshlog doc --write`); examples: `docs/examples/log-format/`.
- All recorded-log tools and most live bench tools read both formats through `tools/meshlog_input.py`.
- Two independent reviews (15, then 6 findings). All are fixed; the last round was checked by tests that fail on the
  version before, not by a third review.
- The converted recordings are still about 24 % larger than the originals (67.4 instead of 54.1 MB).

Still open:

- These live tools read only old lines and change together with the firmware: `gwbench/gwrun.py` with `gwguard.py`,
  `a4_net_checks`, `a4_kiss_checks`, `toggle_soak`, `dtr_replay`, `au_gate_burst`, `clock_drift` (live part),
  `eth03_probe`, `rm_strict_bench`, `web_stall_client`.
- The live readers were proven with fed-in bytes only, not on a node.
- Boot text that lands in an unfinished line stays part of that line, which counts as broken. Cutting it out would let a
  radio message forge a line.

## Next: wave 3, the firmware

On its own branch. In addition to the list under wave 0:

- One function prints a line: number and output under one lock, one write, uptime from a 64 bit counter, at most 600 bytes
  (the last text is shortened with `...` and its quote closed). Not through `printfdeb()`: it strips `;` and has a 300 byte
  format buffer.
- No secret in any line: remote switch text (`{MCP}`) masked, no T-Deck key, no WiFi password, no Bluetooth PIN.
- Every event a tool needs carries all values of its old line; a source check compares the calls with `events.tsv`.
- `ms` only where it differs from the uptime. `sys.boot` carries what tells nRF52 from ESP32.
- Prints that say success or failure in one call become two events.
- First step: the print function and three converted files, measured on the RAK4631, before the rest is converted.

## Wave 3, step 1: print function and three files (measured on the RAK4631, uncommitted)

- `src/mesh_log.{h,cpp}`, `src/mesh_log_format.h`: 2,461 B flash, 606 B RAM. Not reducible by inlining or 32 bit numbers.
- `lora_functions.cpp`, `udp_functions.cpp`, `txring_functions.cpp`: 1,197 B saved, the trial compile had promised 3,190 B
  (38 %). Reason: the real lines name every value, the trial used placeholders.
- Image so far: 765,240 to 766,232 B (+992). New estimate for the whole switch: about 19 KB x 38 % minus the function,
  so 4 to 5 KB net instead of 19.
- Level D lines in these three files cost 1,917 B of the 7,023 B that all new log lines take there.
- Operator decision 2026-12-23: every debug line stays in every build. Next: advisor pass, commit, then the other files.

## Wave 3, step 1: review fixes

Rules for every file converted from here on:

- One occurrence, one core event: `rx.drop`, `tx.start`, `tx.done`, `tx.fail`, `rx.pkt`, `tx.pkt` once per
  occurrence and outcome. A second debug line about the same thing is `rx.debug`, `tx.debug`, `radio.state` or
  `rx.state`, level D, and still translates to the wording the tools know.
- A message text goes into one single `"%s"` (the `{MCP}` mask works per argument).
- No blank padding and no printf flags in a format: only `%0Nd` widths.
- Call check, one file: `MLOG_CHECK_FILE=src/<file>.cpp uv run --quiet --with pytest pytest -q
tools/tests/test_meshlog_calls.py`. New words for `why=`, `res=`, `what=`, `state=` go to
  `tools/meshlog/words.tsv`; a call that differs on purpose to `tools/meshlog/call_exceptions.tsv`, with a reason.

`sys.clock` is hooked: at boot once the clock holds a valid year, after a change of more than 1 s, hourly
(`src/clock_log.h`, `clockLogPoll()` in both main loops).

### Step 1 result (committed)

- Function, `sys.clock` hooks, the three files and the call check. RAK4631 766,744 B flash (+1,504 against the start of the
  campaign branch), Heltec V3 1,951,881 B. Not run on a node yet: cut lines, stalled USB, `sys.clock`.
- Two independent reviews (12, then 7 findings); the firmware part was approved, the last round on the call check was done
  by the orchestrator: 20 of 22 planted mistakes are caught.
- What the call check cannot see, so the reviewer looks at it: a value missing in one of two variants of the same line, and
  the words a variable can hold (`word` exceptions).

How to convert a file: rows of the file in `docs/log-format-sorting.tsv`, old call at commit `ebe1434d`; then
`MLOG_CHECK_FILE=src/<file>.cpp uv run --quiet --with pytest pytest -q tools/tests/test_meshlog_calls.py`.

### Step 2 result: all remaining files

Sizes against `ebe1434d` (bytes):

| Board       | Flash before | Flash now | Difference | RAM    |
| ----------- | ------------ | --------- | ---------- | ------ |
| RAK4631     | 765,240      | 761,280   | -3,960     | +520   |
| T-Echo      | 528,324      | 526,716   | -1,608     | +512   |
| T114        | 516,120      | 516,936   | +816       | +1,168 |
| Heltec V3   | 1,950,689    | 1,939,329 | -11,360    | +512   |
| T-Beam      | 2,008,325    | 1,995,717 | -12,608    | +520   |
| T-Deck Plus | 2,630,549    | 2,613,709 | -16,840    | +520   |

- 37 board variants build, `esp32-external-radio` with a dummy address, INSTRUMENT builds of RAK4631, V3 and T-Deck Plus too.
- The wave 0 list had a gap: 70 lines behind the wrapper `auLog()` and in `src/udp_hold.h`. Rows L2273 to L2342; all kept,
  none removed, because the approval covers only the 485 listed lines.
- Three reviews of the diff, no behaviour change found. Fixed on the way: one rejected frame wrote up to three `rx.drop`;
  successes logged as failures (split send, settings saved after a retry); joined lines came back as only one of their old lines
  (GPS, TX gate, radio use, Ethernet address).
- Not converted, on purpose: `[HMARK]` and heap trace output of bench builds, `log_w`/`log_e` lines of the ESP32 libraries.

What a tool or test can no longer show:

- `tdeck_harness.py`: which key arrived (the character is not logged). `map_persist_check` reports "inconclusive", because
  the callsigns of restored map markers are not logged.
- The list `GONE` in `tools/tests/test_meshlog_tool_patterns.py` names every search text without a line, with the reason.
- `test_setlog_lines`: the length limits of the removed text builders (now `MLOG_LINE_MAX`). `test_dm_stats`: a maximum
  value instead of the clamp. `test_tft_backlight`: 0 lines instead of 1 for the released sprite. `test_udp_send_twin`: `--via`
  no longer changes the line. `test_live_haz_drivers_a`: the check for a variable that no longer exists.
  `test_udp_frame_diff`: lines the frozen copy never captured are left out of the comparison.

Open:

- Core events still to look at: several `sys.boot`/`sys.ready` lines per boot, two `wifi.state` lines on `--wifi on`,
  `bq27220` setup steps under `batt.state`, `tx.fail what=leak`.
- The update program in the safeboot partition is a separate program and still writes its old plain lines (`OTA Progress ...`).

## Wave 5: bench run (2026-12-23)

Nodes: DK5EN-90 (RAK4631), DK5EN-14 (T-Deck Plus), DK5EN-92 (T-Beam).

- Bug found and fixed (`ba2fa526`): on the nRF52 a log line could start behind typed text or an unfinished answer
  (`--onewire gp~1 30.005 ...`). The ESP32 boards already handled this.
- 10 minutes over USB on all three nodes: no line lost while a program was reading. Lines written while nobody reads are
  lost on the T-Deck beyond the size of its output buffer; the gap in the line number shows it.
- USB and network console of the T-Deck, 100 s side by side: the same 44 lines.
- Logger on rpizero, DK5EN-92 over the network for 15 minutes: 2,837 lines, no reconnect, no broken line. 10 lines in a row
  missing, visible in the line numbers: the node was checking for an update and had only 3.5 KB of memory left at the lowest
  point. The network console drops output instead of waiting, as it did before the new format.
- Log volume: the same events need 41 % (RAK4631), 66 % (T-Deck) and 71 % (T-Beam) more text than in the old wording. The
  removed noise lines are not counted, so this is not the change of the whole log.
- Update over WiFi on DK5EN-14 and DK5EN-92 (`tools/bench/ota_regression.py --settings-check`): PASS, settings unchanged.
- Full bench test (`tools/bench/bench_suite.py --flash --no-ota`): 17 of 20 steps passed at once. Four checks failed. Three
  passed when repeated alone: LoRa of the RAK (its partner had no test firmware yet), page order of the OLED (needs an empty
  message memory), stalled USB of the T-Deck (one gap of 333 ms in the display code, not seen again). The fourth, `trim` on
  the T-Deck, shows 19 instead of 50 messages in the list; 41.6 KB of memory were free, right at the 40 KB limit below
  which old messages are dropped, so probably the known TD-37. Not compared with a build before this branch.
