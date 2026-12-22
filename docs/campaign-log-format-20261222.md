# LOG-FORMAT-01: one structured log format, less flash

Status 2026-12-23: approved by the operator: short readable lines, and log noise that nobody needs is removed. Wave 0
running. No log line changed yet.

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
