# MeshCom node logs: the old format, the new format, and how to read both

State: 2026-12-25. For authors of apps, loggers and analysis tools, in any programming language.

A MeshCom node is a small radio device that runs the MeshCom firmware (its program). It writes a
text log: one line for each thing that happens. This document explains how those lines look.

- All events with their values: [log-format-events.md](log-format-events.md).
- Example files: [old.log](examples/log-format/old.log), [new.log](examples/log-format/new.log) and
  the expected result for every line, [expected.jsonl](examples/log-format/expected.jsonl). This is a
  file with one JSON object per line.
- Long reference of the old lines (firmware before v4.41a.12.25): [how-to-read-meshcom-logs.md](how-to-read-meshcom-logs.md).

## 1. In short

- The old lines grew over years. Each part of the firmware had its own wording.
- The new format has one shape for every line: a marker, a time, a running number, a level, an event
  name and named values.
- A new line carries the marker `~1`. No old line starts like that.
- **Firmware of this fork writes the new format from v4.41a.12.25 on.** There is no switch back.
  One exception: while a node updates itself over WiFi, a small separate program runs, and it still
  writes plain old lines. Older firmware writes old lines.
- **Command answers stay as they are.** A command answer is the text a node prints when you type a
  command. Only log and debug lines change.
- To find out what a log file holds, run this in the repository:

```sh
python3 -m tools.meshlog stats mylog.txt
```

It counts old lines, new lines, other lines, broken lines, lost lines, reboots and events. It reads
plain text and `.gz` files.

## 2. Tell old from new, line by line

**What ends a line:** a line feed (byte `0x0A`, `\n`), and nothing else. One carriage return in front
of it (`\r`) is dropped. Do not split at anything else. A radio message inside a line can hold a
lone carriage return, a form feed or the Unicode line separator U+2028. Several ready-made line
readers split there too, for example Python's `splitlines()` and Python files opened without
`newline="\n"`.

Decide for each line on its own.

| The line                                                  | It is                                       |
| --------------------------------------------------------- | ------------------------------------------- |
| starts with `~1` and a space                              | a new line                                  |
| starts with a recorder's timestamp, then `~1` and a space | a new line                                  |
| starts with `~` and another number                        | a new line of a version you do not know     |
| anything else                                             | an old line, a command answer, or free text |

A recorder is the program that saves the log, for example a serial terminal or a network logger. It
may put its own timestamp in front of each line. That stamp belongs to the recorder, not to the
node.

```text
2026-12-23 12:00:08.114  ~1 86408.100 5 I gw.pkt dir=down msg=E9F11105
```

In front of the marker may stand up to 48 characters, and only these:

- digits, blanks and tabs;
- the signs `: . , + - / [ ]`;
- the capital letters `T` and `Z`, as in `2026-12-23T12:00:08Z`.

The last of these characters is a blank or a tab. So `12:00:08 `, `1798027208.114 ` (seconds since
1970), `[1] ` and a date with a time are all stamps.

Two stamps with other letters are accepted too:

- the one of a raw terminal capture: `[20810.12h.00m.08s.114] ` (days since 1970, hours, minutes,
  seconds, milliseconds);
- the one of the latency measurement in this repository: `12.345 R ` or `12.345 S ` (seconds with a
  fraction, then `R` or `S` for the node the line came from).

Anything else in front of `~1` makes it an old line or free text. Look for the marker only at these
two places: a radio message can contain the characters `~1`.

A recording can start in the middle: do not wait for a start line. A recording can contain both
formats, for example when the node was updated while the recorder ran. Never decide the format once
for a whole file.

## 3. The new line

```text
~1 3812.407 5121 I gw.rx kind=OTHER len=55
|  |        |    | |     |
|  |        |    | |     values: name=value, separated by one space
|  |        |    | event: area and name
|  |        |    level
|  |        running number
|  uptime in seconds
marker and format version
```

### 3.1 The parts

- **Marker** `~1`. The tilde marks the line, the number is the format version.
- **Uptime**: the time since the node started, in seconds, always with three digits after the point
  (milliseconds). It is not the time of day. The node counts it in 64 bits, so it does not wrap.
  The old lines' `t=`, `ts=` and `;ms;` stamps are this time; no event repeats it as a value.
- **Running number**: counts the lines the node writes. It goes from 0 to 65535. After 65535 comes 0.
  This is called the wrap. A line that is switched off takes no number. A line that gets lost on its
  way out of the node does, so the gap shows it. The node reads the uptime, takes the number and
  writes the line under one lock, so both rise from line to line as the node sends them.
- **Level**: `E` error, `W` warning, `I` event, `D` debug.
- **Event**: what happened, as `area.name`, for example `rx.pkt` (area: reception, name: packet).
  Lower case letters, digits and `_`.
- **Values**: `name=value` pairs. An event carries only the values that apply, so every value can be
  missing. Read them by name, never by position.

### 3.2 Quoting and escapes

A value without spaces stands as it is: `dst=9999`. A value with spaces stands in double quotes.
Only one value per line can be quoted, and it is always the last one. An empty value is written as
`name=`.

A value without quotes never holds a space or a control character, and never starts with a double
quote. The node writes `_` in place of each.

```text
~1 86411.000 9 I rx.pkt via=rf dst=DK5EN-90 text="say \"hi\" \\ tab\x09done"
```

An escape is a short code that starts with a backslash. It is used only inside quotes.

| In the line | Means                                                        |
| ----------- | ------------------------------------------------------------ |
| `\"`        | a double quote                                               |
| `\\`        | a backslash                                                  |
| `\xNN`      | one byte of a control character, `NN` in hexadecimal (UTF-8) |

A control character here is U+0000 to U+001F, U+007F to U+009F, and the two separators U+2028 and
U+2029. Each is written as its UTF-8 bytes: a line feed is `\x0a`, U+2028 is `\xe2\x80\xa8`. So
decode a run of `\xNN` as UTF-8, not byte by byte.

Outside quotes a backslash is a normal character. Text is UTF-8. A recording can hold damaged bytes,
so decode with replacement characters instead of failing.

Semicolons never separate anything in the new format. A semicolon inside a value is normal text.

**Length:** a line has at most 600 bytes, its end included. To stay inside, the node shortens the
last quoted text and still closes the quote. A shortened text ends with `...`. Lists and hex values
are never cut.

### 3.3 The exact grammar

In ABNF (Augmented Backus-Naur Form, the grammar notation of RFC 5234):

```abnf
line      = [stamp] "~1" SP uptime SP number SP level SP event *(SP pair) [SP quoted]
stamp     = (*47stampchar / rawstamp / dirstamp) (SP / HTAB)
stampchar = DIGIT / SP / HTAB / ":" / "." / "," / "+" / "-" / "/" / "[" / "]" / %x54 / %x5A
rawstamp  = "[" 1*DIGIT "." 1*DIGIT %x68 "." 1*DIGIT %x6D "." 1*DIGIT %x73 "." 1*DIGIT "]"
dirstamp  = 1*12DIGIT "." 1*9DIGIT SP (%x53 / %x52)
uptime    = 1*12DIGIT "." 3DIGIT
number    = 1*5DIGIT                 ; 0 to 65535
level     = "E" / "W" / "I" / "D"
event     = part "." part
part      = 1*32(%x61-7A / DIGIT / "_")
name      = 1*40(ALPHA / DIGIT / "_")
pair      = name "=" [bare]
bare      = first *nonspace          ; may hold quotes and backslashes after the first character
first     = %x21 / %x23-7E / %xA0-2027 / %x202A-10FFFF ; not a space, not a double quote
nonspace  = %x21-7E / %xA0-2027 / %x202A-10FFFF        ; no space, no control character
quoted    = name "=" DQUOTE *(plain / escape) DQUOTE
plain     = %x20-21 / %x23-5B / %x5D-7E / %xA0-2027 / %x202A-10FFFF
escape    = "\" DQUOTE / "\\" / "\x" 2HEXDIG
```

`stamp` is the recorder's timestamp from section 2 (`%x54` is `T`, `%x5A` is `Z`, `%x53` is `S`,
`%x52` is `R`). The regular
expressions in section 4 are the tested form of this grammar.

A list value is words separated by commas: `path=DK5EN-91,DK5EN-92`. A `hex` value is a string of
hexadecimal digits. Keep it as a string: a message id such as `00001234` is not a number. The type of
each value is in [log-format-events.md](log-format-events.md).

### 3.4 Wall time and `sys.clock`

Wall time is the date and time on a clock. The uptime never jumps, but the node clock can: it is set
by a time server, by GPS or by hand. So lines carry the uptime, and one event tells the wall time:

```text
~1 86400.000 1 I sys.clock time=2026-12-23T12:00:00 src=ntp
```

`time` is the node's local time, without a time zone. `src` says where the node got it. The node
writes this line at boot once it knows the time, after each clock change of more than a second and
every hour.

```text
boot time         = time of the sys.clock line - its uptime
wall time of line = boot time + uptime of the line
```

Always use the latest `sys.clock` line. After a reboot, forget the old one. Lines before the first
`sys.clock` have no wall time, unless you apply the first one backwards yourself. A converted old
recording can hold `time=12:00:00` without a date; the minimal reader gives no wall time then.

### 3.5 Lost lines and reboots

A recording can lose lines, for example when the network is slow. Compare each running number with
the one before:

```text
step = (number - last number) modulo 65536
```

Check these in order:

- The number is 1 to 16 back, you counted exactly this number as lost, and the uptime is not higher
  and at most 2 s lower: the line is late, it was overtaken on its way to the recorder. No reboot, no
  lost lines, wall time stays. Keep comparing with the newest line, not with this one.
- The uptime is lower than on the line before, or `step` is larger than 32768: the node restarted.
  This is a reboot. Count no lost lines there.
- `step` is 1: nothing is lost.
- `step` is larger than 1: `step - 1` lines are lost.

A late line was counted as lost when the line after it arrived first. For a total, take one off per
late line.

Limits: a loss of exactly 65536 lines cannot be seen. A restart within the first 2 s of the run
before looks like a late line if its number was counted as lost. Keep one node per file, or keep this
state per node.

### 3.6 Cut lines

A node starts each line at the beginning of a line. A line can still be cut: by the node, when its
output is stalled (a USB or network connection that nobody reads takes only a part), or by the
recorder. On nRF52 nodes a line can also stand behind an unfinished piece of a command answer; a reader
that wants the marker at the line start does not see it, and the next running number shows the gap.

- The head is incomplete (`~1 86424.0`): the line is broken. It has no number, so it counts as lost.
- A quoted value has no closing quote: the line is broken. Do not trust the values as complete.
- A cut between two values, or inside a value without quotes, cannot be seen. The line looks valid.
  Check the values you need.

Keep broken lines and their raw text. Never drop them without a trace.

### 3.7 What never stands in a line

No event holds a password, a key or a PIN. The text of a remote switch message (`{MCP}...`, in
upper or lower case) is masked by the firmware wherever a line shows the text of a message.

### 3.8 What you do not know

- **Unknown event**: no error. Keep it or skip it.
- **Unknown value name**: no error. Ignore it.
- **Unknown version** (`~2` or any number but 1): do not interpret the line. Report it to the user.
  Do not guess.

## 4. Rules for a robust reader

- [ ] Split at `\n` only, drop one `\r` in front of it.
- [ ] Decide old or new per line.
- [ ] Look for the marker at the start of the line or behind a recorder stamp, nowhere else.
- [ ] Accept as a stamp only the characters of section 2, at most 48, the last one a blank or tab.
- [ ] Start reading anywhere in a file.
- [ ] Never stop with an error on a line. Mark it broken, keep the raw text.
- [ ] Ignore unknown events and unknown value names.
- [ ] Do not interpret an unknown version, report it.
- [ ] Read values by name. Accept that any value is missing.
- [ ] Keep `hex` and `word` values as strings.
- [ ] Remove escapes only inside quotes, and decode a run of `\xNN` as UTF-8.
- [ ] Count lost lines, late lines and reboots from the running number and the uptime.
- [ ] Take wall time from `sys.clock`, not from the recorder's stamp. A recorder stamps a burst of
      lines with one time.

### 4.1 A complete minimal reader in Python

Standard library only. It returns strings: convert a value to a number where the event list says
`int` or `float`. The tests of this repository run exactly this code against the example files.

```python
import re
from datetime import datetime, timedelta

STAMP = r"(?:(?:\d{1,12}\.\d{1,9} [SR]|[0-9 \t:.,+\-/TZ\[\]]{0,47}|\[\d+\.\d+h\.\d+m\.\d+s\.\d+\])[ \t])?"
START = re.compile(STAMP + r"~(\d{1,3})(?= |$)", re.A)
HEAD = re.compile(r"~1 (\d{1,12}\.\d{3}) (\d{1,5}) ([EWID]) ([a-z0-9_]{1,32}\.[a-z0-9_]{1,32})(?= |$)", re.A)
PAIR = re.compile(r' ([A-Za-z0-9_]{1,40})=(?:"((?:[^"\\]|\\.)*)"[ \t]*$|([^" ][^ ]*|(?![^ ])))', re.A)
ESCAPE = re.compile(r"((?:\\x[0-9A-Fa-f]{2})+)|\\(.)")


def unescaped(found):
    run, char = found.groups()
    if run is None:
        return char
    return bytes.fromhex(run.replace("\\x", "")).decode("utf-8", "replace")


def parse(text):
    """One line. None if it is not a new-format line."""
    text = text.rstrip("\r\n")
    start = START.match(text)
    if not start:
        return None
    if int(start[1]) != 1:
        return {"version": int(start[1])}  # report it, read nothing else
    head = HEAD.match(text, start.start(1) - 1)
    if not head or int(head[2]) > 65535:
        return {"version": 1, "broken": True}
    values, pos = {}, head.end()
    while pair := PAIR.match(text, pos):
        name, quoted, bare = pair.groups()
        if quoted is not None:
            bare = ESCAPE.sub(unescaped, quoted)
        values[name], pos = bare, pair.end()
    return {"version": 1, "broken": text[pos:] not in ("", " "), "uptime": float(head[1]),
            "number": int(head[2]), "level": head[3], "event": head[4], "values": values}


def read(lines):
    """Parsed new lines, with lost lines, late lines, reboots and wall time."""
    last = boot = None
    missing = set()  # numbers counted as lost
    for text in lines:
        line = parse(text)
        if line and "number" in line:
            line["gap"], line["reboot"], line["late"] = 0, False, False
            if last:
                step = (line["number"] - last["number"]) % 65536
                lower = round(last["uptime"] - line["uptime"], 3)
                if 0 < -step % 65536 <= 16 and line["number"] in missing and 0 <= lower <= 2:
                    line["late"] = True  # overtaken on its way here
                    missing.discard(line["number"])
                elif line["uptime"] < last["uptime"] or step > 32768:
                    line["reboot"], boot = True, None
                    missing.clear()
                else:
                    line["gap"] = max(step - 1, 0)
                    recent = {(line["number"] - k) % 65536 for k in range(1, 17)}
                    missing &= recent
                    missing |= {(line["number"] - k) % 65536 for k in range(1, min(step, 17))}
            if not line["late"]:
                last = line
            if line["event"] == "sys.clock":
                try:
                    now = datetime.fromisoformat(line["values"].get("time", "").rstrip("Z"))
                    boot = now - timedelta(seconds=line["uptime"])
                except (ValueError, OverflowError):
                    pass
            try:
                line["wall"] = boot + timedelta(seconds=line["uptime"]) if boot else None
            except OverflowError:
                line["wall"] = None
        if line:
            yield line
```

Use it like this:

```text
with open("mylog.txt", encoding="utf-8", errors="replace", newline="\n") as log:
    for line in read(log):
        print(line)
```

The full reader of this repository is `tools/meshlog/reader.py`. It reads both formats, types the
values and accepts the same stamps.

### 4.2 The same pattern in JavaScript

The same expressions. Split the file at `\n` only, then hand the lines to `read`:

```js
const STAMP = String.raw`(?:(?:\d{1,12}\.\d{1,9} [SR]|[0-9 \t:.,+\-/TZ\[\]]{0,47}|\[\d+\.\d+h\.\d+m\.\d+s\.\d+\])[ \t])?`;
const START = new RegExp("^" + STAMP + String.raw`~(\d{1,3})(?= |$)`);
const HEAD =
  /^~1 (\d{1,12}\.\d{3}) (\d{1,5}) ([EWID]) ([a-z0-9_]{1,32}\.[a-z0-9_]{1,32})(?= |$)/;
const PAIR =
  / ([A-Za-z0-9_]{1,40})=(?:"((?:[^"\\]|\\[^\n])*)"[ \t]*$|([^" ][^ ]*|(?![^ ])))/y;
const ESCAPE = /((?:\\x[0-9A-Fa-f]{2})+)|\\([^\n])/g;
const UTF8 = new TextDecoder("utf-8", { ignoreBOM: true });

function unescaped(_, run, char) {
  if (run === undefined) return char;
  const bytes = run.split("\\x").slice(1);
  return UTF8.decode(Uint8Array.from(bytes, (h) => parseInt(h, 16)));
}

function parse(line) {
  const text = line.replace(/[\r\n]+$/, "");
  const start = START.exec(text);
  if (!start) return null;
  const version = Number(start[1]);
  if (version !== 1) return { version };
  const body = text.slice(start[0].length - start[1].length - 1);
  const head = HEAD.exec(body);
  if (!head || Number(head[2]) > 65535) return { version, broken: true };
  const values = {};
  let pos = head[0].length;
  PAIR.lastIndex = pos;
  for (let pair; (pair = PAIR.exec(body)); pos = PAIR.lastIndex) {
    const [, name, quoted, bare] = pair;
    values[name] =
      quoted === undefined ? bare : quoted.replace(ESCAPE, unescaped);
  }
  const rest = body.slice(pos);
  return {
    version,
    broken: rest !== "" && rest !== " ",
    uptime: Number(head[1]),
    number: Number(head[2]),
    level: head[3],
    event: head[4],
    values,
  };
}

function* read(lines) {
  let last = null;
  let boot = null; // start of the node, in milliseconds
  let missing = []; // numbers counted as lost
  for (const text of lines) {
    const line = parse(text);
    if (!line) continue;
    if (line.number !== undefined) {
      line.gap = 0;
      line.reboot = false;
      line.late = false;
      if (last) {
        const step = (line.number - last.number + 65536) % 65536;
        const back = (65536 - step) % 65536;
        const lower = Math.round((last.uptime - line.uptime) * 1000);
        const known = missing.includes(line.number);
        if (back > 0 && back <= 16 && known && lower >= 0 && lower <= 2000) {
          line.late = true; // overtaken on its way here
          missing = missing.filter((n) => n !== line.number);
        } else if (line.uptime < last.uptime || step > 32768) {
          line.reboot = true;
          boot = null;
          missing = [];
        } else {
          line.gap = Math.max(step - 1, 0);
          missing = missing.filter(
            (n) => (line.number - n + 65536) % 65536 <= 16,
          );
          for (let k = 1; k < Math.min(step, 17); k++)
            missing.push((line.number - k + 65536) % 65536);
        }
      }
      if (!line.late) last = line;
      const up = Math.round(line.uptime * 1000);
      if (line.event === "sys.clock") {
        const time = (line.values.time ?? "").replace(/Z$/, "");
        const now = Date.parse(`${time}Z`);
        if (!Number.isNaN(now)) boot = now - up;
      }
      // the wall clock has no time zone: read it from the ISO text as it is
      const wall = boot === null ? null : new Date(boot + up);
      line.wall =
        wall && wall.getUTCFullYear() <= 9999
          ? wall.toISOString().slice(0, -1)
          : null;
    }
    yield line;
  }
}
```

## 5. The old format

An old line has no single shape. Most lines start with a tag, a word in square brackets or a label
such as `MH-LoRa`. A packet is one radio message. The main line families, shortened:

| Family             | Example                                                        | New event             |
| ------------------ | -------------------------------------------------------------- | --------------------- |
| packet heard       | `12:00:00 MH-LoRa 064 ! xE9F11102 H02 S0 T1 M00 DK5EN-91>*...` | `rx.pkt` (`via=mh`)   |
| packet sent        | `12:00:04 TX-LoRa  064 ! xE9F11102 H01 S0 T1 M01 ...`          | `tx.pkt` (`via=rf`)   |
| from the server    | `12:00:08 RX-UDP  051 : xE9F11105 H02 ...`                     | `rx.pkt` (`via=udp`)  |
| log: reception     | `12:00:00 [LOG] 064 ! xE9F11102 ... RSSI:-112 SNR:-7 ...`      | `rx.pkt` (`via=log`)  |
| log: relay         | `12:00:00 [LOG] RLY xE9F11102 ! H02 q=tx prio=3 slot=4`        | `relay.queue`         |
| log: transmission  | `12:00:03 [LOG] TX xE9F11102 ! H02 prio=3 src=r ...`           | `tx.start`            |
| log: gateway       | `12:00:05 [LOG] GWU xE9F11102 ! H02 t=86400100`                | `gw.pkt`              |
| log: bad frame     | `12:00:09 [LOG] ERR rssi=-118 snr=-9 len=61 ...`               | `rx.drop` (`why=crc`) |
| debug              | `[MC-DBG] RX_DEDUP_DUP msg_id=E9F11102 slot=12`                | `rx.dedup`            |
| debug: radio state | `[MC-SM] TX_PREPARE -> TX_ACTIVE rc=0`                         | `radio.state`         |
| free memory        | `[HEAP] 12:00:10 101234 88100 65524 (mon)`                     | `sys.heap`            |
| neighbour table    | `[NBR]\|EDGE\|15\|DK5EN-91\|DK5EN-92\|...`                     | `nbr.rec`             |

RSSI is the received signal strength in dBm, SNR the signal to noise ratio in dB. A gateway is a
node that connects the radio network to a server on the internet. The neighbour table lines have
their own description: [nbr-logformat.md](nbr-logformat.md).

Traps:

- **Semicolons disappear.** The firmware removes `;` from its line templates, unless the node is in
  CSV mode (comma separated values, `--debug csv`). The same line can look like
  `[HEAP];12:00:40;101234;...` or `[HEAP] 12:00:40 101234 ...`. Accept both.
- **No uniform tag.** Some lines have no tag at all (`OnRxDone`), some put the node time in front of
  the tag, some behind it.
- **Node time has no date.** It is `HH:MM:SS` from the node clock. Before the node knows the time it
  reads `00:00:00`. Many lines have no time at all.
- **Which lines appear depends on switches** that the node's owner sets, such as `--loradebug` and
  `--setlog`.

The long reference lists every field and more traps:
[how-to-read-meshcom-logs.md](how-to-read-meshcom-logs.md).

## 6. Old to new

The lines most tools read:

| Old line                        | New event                 | Values to look at                  |
| ------------------------------- | ------------------------- | ---------------------------------- |
| `MH-LoRa`, `RX-LoRa2`, `RX-UDP` | `rx.pkt`                  | `via`, `msg`, `src`, `dst`, `path` |
| `TX-LoRa`, `TX-UDP`, `NEW-...`  | `tx.pkt`                  | `via`, `msg`, `dst`                |
| `[LOG]` reception               | `rx.pkt` with `via=log`   | `rssi`, `snr`, `dupflag`, `own`    |
| `[LOG] RLY`                     | `relay.queue`             | `res`, `prio`                      |
| `[LOG] TX`                      | `tx.start`                | `wait`, `q`, `cad`                 |
| `[LOG] STAT`                    | `ring.stat` (`kind=stat`) | `util`, `newid`, `dup`, `txfail`   |
| `[LOG] GWI`, `GWU`              | `gw.pkt`                  | `dir`, `msg`                       |
| `[LOG] ERR`                     | `rx.drop` (`why=crc`)     | `rssi`, `snr`, `len`               |
| `[RETX]` retransmit and stop    | `ring.retx`, `ring.stop`  | `why`, `msg`                       |
| `[HEAP]`                        | `sys.heap`                | `free`, `min`, `max_alloc`         |

The tools are in this repository, in `tools/meshlog/` (Python 3.11 or newer, no extra packages; the
bench and analysis tools that read node logs say so and stop under an older one). Run them from the
repository root.

```sh
python3 -m tools.meshlog stats mylog.txt
python3 -m tools.meshlog convert old.txt new.txt
python3 -m tools.meshlog classic new.txt > old-again.txt
```

- `stats` counts what a file holds.
- `convert` rewrites an old recording in the new format. The old lines have no uptime and no running
  number, so these are estimates. Lines it does not recognize stay as they are.
- `classic` turns new lines back into old lines, for tools that still search for old wording. Events
  without an old line are left out and counted on the error output. The old millisecond stamps come
  from the uptime. Before the first `sys.clock` of a run the node time comes from the recorder's
  stamp if it has a date, else it is `00:00:00`. A translated line never holds a raw control
  character. An event that lacks a reading its old line had is left out and
  counted, never filled with a zero.

A Python program can import `read_log` from `tools.meshlog`: it returns the same events for both
formats.

## 7. Promise of stability

The promise holds since v4.41a.12.25, the first firmware release that writes `~1`. It covers two
things:

- the line format: marker and head, the rules for separating, quoting and escaping, what ends a
  line, the length limit;
- the **core events**: their names, and the names, types and units of their values.

The core events are the ones other projects need: `rx.pkt`, `tx.pkt`, `relay.queue`, `tx.start`,
`tx.done`, `tx.fail`, `rx.drop`, `msg.ack`, `ring.stop`, `gw.pkt`, `gw.state`, `wifi.state`,
`eth.state`, `sys.boot`, `sys.ready`, `sys.reset`, `sys.heap`, `sys.clock`, `nbr.rec`, `batt.state`
and `gps.fix`. [log-format-events.md](log-format-events.md) marks them with `Core: yes`.

One occurrence gives one core line per outcome. The core events `rx.pkt`, `tx.pkt`, `rx.drop`,
`tx.start`, `tx.done` and `tx.fail` are written once for a frame that was heard, sent or lost. A
second, more detailed debug line about the same occurrence is another event: `rx.debug`,
`tx.debug`, `radio.state` or `rx.state` (level `D`). So counting core lines counts occurrences. A
core line can depend on a switch that is off; then there is none.

**All other events may change with any firmware release**: renamed, removed, other values. Expect
this first of all from the bench events (`instr.*`) and from level `D`.

Allowed without a new version number:

- new events and new areas;
- new values in an existing event, at any position before a quoted last value;
- new words for a value such as `why` or `what`;
- a value that is left out because it does not apply;
- any change to an event that is not a core event.

So a reader must ignore what it does not know and must not depend on the order of values.

Needs a new version number (`~2`):

- another head of the line (marker, uptime, running number, level, event);
- other rules for separating, quoting, escaping or ending a line;
- a removed or renamed core event, or a new name, type or unit for one of its values.

## 8. For changes to the firmware

- Every debug line stays in every build.
- One occurrence gives one core event per outcome (section 7); a second line about it is a debug event.
- A message text goes into one single `"%s"`, so that the `{MCP}` mask applies. No padding and no
  `printf` flags in a format, only `%0Nd` widths.
- The call check `tools/tests/test_meshlog_calls.py` compares every `mlog()` call with the event list
  `tools/meshlog/events.tsv`. New words for `why=`, `res=`, `what=`, `state=` go to
  `tools/meshlog/words.tsv`; a call that differs on purpose goes to
  `tools/meshlog/call_exceptions.tsv`, with a reason. One file alone:
  `MLOG_CHECK_FILE=src/<file>.cpp uv run --quiet --with pytest pytest -q tools/tests/test_meshlog_calls.py`.
