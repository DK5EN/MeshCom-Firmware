# LOG-FORMAT-01: one structured log format, less flash

Status 2026-12-23: wave 0 done, waves 1 and 2 (reader, format document) next. No log line changed yet.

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

    ~1 3812.407 5121 I gw.rx type=CET len=55
    ~1 3812.655 5122 W radio.crc rssi=-118 snr=-9 len=61

- `~1` at the start of the line is marker and format version. No old line starts like this.
- Uptime in seconds; it never jumps. A `sys.clock` line gives the wall clock at boot, after each clock change and hourly.
- The running number shows lost lines. Level: E error, W warning, I event, D debug.
- No semicolons (`printfdeb()` removes them). Text with spaces stands in quotes, always as the last value.
- Each line leaves the node in one write and starts at the beginning of a line.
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
- No secret in any line: key presses without the character, no WiFi password, no remote-switch password.
- One call that prints success or failure becomes two events (`L0272`: `au.state` and `au.fail`).
- `sys.boot` carries `loopstack_words` (`gwguard.py`); `ring.stop` carries `msg` (`own_echo_bench.py`).
- One line per packet and outcome: tighten `rx.state` and `radio.state`.
- Check old recordings for secrets before one becomes test data or an example.

## Wave 1: the reader (`tools/meshlog/`)

One Python package reads both formats and returns the same events. Nothing else parses log lines afterwards.

| File            | Content                                                                                          |
| --------------- | ------------------------------------------------------------------------------------------------ |
| `events.tsv`    | the event list: event, level, gate, values, meaning. Source for reader, document and source lint |
| `old_lines.tsv` | old line pattern, event, fixed values, names of the captured values                              |
| `reader.py`     | `parse_line()`, `read_log()`; decides per line whether it is old, new or no log line             |
| `writer.py`     | event to new line; `python3 -m tools.meshlog convert OLD NEW` rewrites an old recording          |

Line grammar, version 1:

- `~1 SP uptime SP number SP level SP area.event *(SP name=value)`; uptime `seconds.milliseconds`, number 0 to 65535, wraps.
- A host timestamp in front of `~1` is allowed; it belongs to the recorder, not to the line.
- A value has no space, or it is the last one and stands in double quotes; inside: `\"`, `\\` and `\xNN` for control bytes.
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

Order: 1a reader and event list (done); 1b translation back; 1c tools; 1d advisor, then the gate.

**Translation back (1b).** `tools/meshlog/classic.py` turns a new line into the old line or lines with the same content.
Existing tools keep their old patterns and get one change at their input, so 85 scripts need no rewrite. New tools use the
events. Old lines pass through unchanged. Proof: a tool's report from an old recording equals its report from the recording
that was converted to the new format and translated back.

Consequence for wave 3: an event that a tool needs must carry every value its old line had.

## Wave 1a result

- `tools/meshlog/`: 201 events (the sorting list plus `sys.clock` and `tx.pkt`), 304 tests.
- Four long recordings of DK5EN-98 (579,135 events) converted to the new format: events and values identical.
- The converted recordings are about 29 % larger (52 to 67 MB): named values cost space on the wire and on disk. Wave 3
  gets it back: 485 calls go, one line per packet, and `ms` goes where the uptime at the start of the line says the same.

## Wave 1b result: translation back

- `loganalyse.sh` gives the same report for the four long recordings and for their converted versions; only the second in the
  node time can differ, because the conversion has to estimate the uptime. `nbrlog.py`, `traceharvest.py` and
  `logharvest.py` give identical results on one of them, `soakstatus.py` too (it found no test messages there).
- `berglog.py` differs in one count: it did not know the current wording of the server heartbeat line, the translation does.
- Wave 3 has to look at: `sys.heap` comes back in the ESP32 form, `loganalyse.sh` tells nRF52 by the old form (use
  `sys.boot`); one new event that replaces two old lines comes back as one of them (`rx.drop why=crc`, `ring.stop why=ack`).
