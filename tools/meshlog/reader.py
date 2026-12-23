"""Parse node log lines of both formats into the same events.

`parse_line` never raises and stays fast on hostile input: every regular expression is free of
nested quantifiers, free text is captured in atomic groups, and lines longer than `MAX_LINE`
are not matched against the pattern table at all. The event list is `events.tsv`, the old
lines are described in `old_lines.tsv`; only the packet line and `[NBR]|...` are parsed by code.
"""

from __future__ import annotations

import gzip
import re
from collections.abc import Callable, Iterable, Iterator
from dataclasses import dataclass, field
from datetime import datetime, timedelta
from pathlib import Path

HERE = Path(__file__).resolve().parent
MAX_LINE = 8192
#: Running numbers wrap here.
NUMBER_MOD = 65536
#: a line up to this many numbers back, its uptime at most so much lower, was only overtaken
REORDER_NUMBERS = 16
REORDER_S = 2.0
#: the millis stamp of old lines (`t=`, `ts=`, `;ms;`). The new format carries it as the uptime,
#: so events.tsv does not list it; a new line has it only where the two differ.
UPTIME_NAME = "ms"
_RAW_STAMP_RE = re.compile(r"(\d{1,6}+)\.(\d\d)h\.(\d\d)m\.(\d\d)s\.(\d{1,3}+)")

Value = str | int | float | list[str]


@dataclass(frozen=True, slots=True)
class Event:
    name: str
    level: str
    gate: str
    values: dict[str, str]  # name -> type, in the order the writer uses
    meaning: str
    core: bool = False  # covered by the promise of stability (docs/log-format.md, section 7)


@dataclass(slots=True)
class Line:
    raw: str
    format: str = "none"  # "old", "new", "none"
    broken: bool = False
    prefix: str = ""  # the recorder's host stamp as written, including its blanks
    node_time: str | None = None  # "HH:MM:SS", old lines only
    version: int | None = None  # new lines only; values other than 1 are not parsed
    uptime: float | None = None
    number: int | None = None
    level: str | None = None
    event: str = ""
    values: dict[str, Value] = field(default_factory=dict)
    gap: int = 0  # lines lost just before this one (read_log)
    reboot: bool = False  # the node restarted just before this one (read_log)
    wall: datetime | None = None  # node wall clock of a new line, from sys.clock (read_log)
    late: bool = False  # overtaken by a later line on its way here (read_log)

    @property
    def host_time(self) -> datetime | None:
        stamp = self.prefix.strip().strip("[]").rstrip("Z")
        try:
            if m := _RAW_STAMP_RE.fullmatch(stamp):  # days since 1970, then the time of day
                days, hours, minutes, seconds, ms = map(int, m.groups())
                return datetime(1970, 1, 1) + timedelta(
                    days=days, hours=hours, minutes=minutes, seconds=seconds, milliseconds=ms
                )
            if stamp[4:5] == "-":
                return datetime.fromisoformat(stamp)
            if len(stamp) > 10 and stamp[:10].isdigit() and stamp[10] == ".":  # epoch seconds
                return datetime.fromtimestamp(float(stamp))
            return None
        except (ValueError, OverflowError, OSError):
            return None


def _load_events() -> dict[str, Event]:
    out: dict[str, Event] = {}
    with open(HERE / "events.tsv", encoding="utf-8") as fh:
        next(fh)
        for row in fh:
            name, level, gate, values, meaning, core = row.rstrip("\n").split("\t")
            pairs = dict(v.split(":") for v in values.split())
            out[name] = Event(name, level, gate, pairs, meaning, core == "core")
    return out


EVENTS = _load_events()

_INT_RE = re.compile(r"-?\d{1,18}+")
_NUM_RE = re.compile(r"-?\d{1,18}+(?:\.\d{1,18}+)?+")


def convert_value(kind: str | None, raw: str) -> Value:
    """Type a raw value; what does not fit its type stays the string it was."""
    if kind == "int":
        return int(raw) if _INT_RE.fullmatch(raw) else raw
    if kind == "float":
        if not _NUM_RE.fullmatch(raw):
            return raw
        return float(raw) if "." in raw else int(raw)
    if kind == "list":
        return raw.split(",") if raw else []
    return raw


def _typed(event: str, raw: dict[str, str]) -> dict[str, Value]:
    spec = EVENTS.get(event)
    if spec is None:
        return dict(raw)
    return {
        k: convert_value(spec.values.get(k, "int" if k == UPTIME_NAME else None), v)
        for k, v in raw.items()
    }


# ---------------------------------------------------------------- old_lines.tsv

_PART_RE = re.compile(r"\{\{|\}\}|\{(\*|[a-z_0-9]+)(?::([a-z0-9]+))?\}")
_TYPED = {
    "int": r"-?\d++",
    "num": r"-?\d++(?:\.\d++)?+",
    "hex": r"[0-9A-Fa-f]++",
    "char": r".",
    "byte": r"[0-9A-Fa-f]{2}",  # a frame type printed as two hex digits
    "x2": r"[0-9A-Fa-f]{2}",  # a number printed with %02X
    "dump": r"[0-9A-Fa-f ]*+",  # bytes with blanks between them
    "slug": r"[A-Za-z0-9][A-Za-z0-9 _\-]*?",  # a part name, e.g. "SX1262 V3"
    "cdate": r"[A-Z][a-z]{2} [ 0-9][0-9] [0-9]{4}",  # the compiler's __DATE__
}
_MONTHS = "Jan Feb Mar Apr May Jun Jul Aug Sep Oct Nov Dec".split()


def _frame_type(raw: str) -> str:
    code = int(raw, 16)
    return chr(code) if code == 0x21 or 0x23 <= code <= 0x7E else raw  # never '"'


def _iso_date(raw: str) -> str:
    month, day, year = raw.split()
    return f"{year}-{_MONTHS.index(month) + 1:02d}-{int(day):02d}" if month in _MONTHS else raw


#: placeholder type -> how the matched text becomes the value
_CONVERT: dict[str, Callable[[str], str]] = {
    "byte": _frame_type,
    "x2": lambda raw: str(int(raw, 16)),
    "dump": lambda raw: raw.replace(" ", ""),
    "slug": lambda raw: re.sub(r"[^a-z0-9]++", "_", raw.lower()),
    "cdate": _iso_date,
}
_TOKEN_RE = re.compile(r"\[[^\]]{0,24}+\]|[A-Za-z0-9_\-]++|\S")
_SKIP_RE = re.compile(r"[ ;.:]*+")


@dataclass(frozen=True, slots=True)
class OldPattern:
    event: str
    fixed: dict[str, str]
    pattern: str
    regex: re.Pattern[str] | None  # None for the lines parsed by code
    weight: int  # literal characters; the most specific pattern is tried first
    convert: tuple[tuple[str, str], ...] = ()  # (name, type) of the values to rewrite


def _split_pattern(pattern: str) -> list[tuple[str, str | None, str | None]]:
    """(literal, placeholder name, placeholder type) triples; the last has no name."""
    parts: list[tuple[str, str | None, str | None]] = []
    lit, pos = "", 0
    for m in _PART_RE.finditer(pattern):
        lit += pattern[pos : m.start()]
        pos = m.end()
        if m.group(1) is None:
            lit += m.group(0)[0]
        else:
            parts.append((lit, m.group(1), m.group(2)))
            lit = ""
    parts.append((lit + pattern[pos:], None, None))
    return parts


def _literal(text: str) -> str:
    # printfdeb turns ';' into a blank, or removes it next to a blank
    out = []
    pieces = re.split(r"(;+|[ \t]+)", text)
    for i, piece in enumerate(pieces):
        if piece.startswith(";"):
            # next to a blank of the pattern the separator may vanish altogether
            before, after = (
                0 <= i + 2 * d < len(pieces) and not pieces[i + d] and pieces[i + 2 * d][:1] == " "
                for d in (-1, 1)
            )
            # in front of a blank it must leave that blank to the next piece
            out.append(";*+" if after else "[; ]*+" if before else "[; ]++")
        elif piece[:1] in (" ", "\t"):
            out.append(r"[ \t]++")
        else:
            out.append(re.escape(piece))
    return "".join(out)


def compile_pattern(pattern: str) -> re.Pattern[str]:
    parts = _split_pattern(pattern)
    out = [_literal(parts[0][0])]
    for i, (_, name, kind) in enumerate(parts[:-1]):
        after, next_name = parts[i + 1][0], parts[i + 1][1]
        group = f"(?P<{name}>" if name != "*" else "(?:"
        if kind:
            out.append(f"{group}{_TYPED[kind]}){_literal(after)}")
        elif after:
            end = "" if next_name else r"\s*+\Z"
            out.append(f"(?>{group}.*?){_literal(after)}{end})")
        elif next_name is None:
            out.append(f"{group}.*+)")
        else:
            raise ValueError(f"two placeholders without text between them: {pattern}")
    out.append(r"\s*+\Z")
    return re.compile("".join(out))


def _key(pattern: str) -> tuple[str | None, str | None]:
    """Dispatch key: the first two tokens, as far as the literal start pins them down."""
    parts = _split_pattern(pattern)
    head, open_end = parts[0][0], len(parts) > 1
    keys: list[str | None] = [None, None]
    pos = 0
    for i in range(2):
        m = _TOKEN_RE.match(head, pos)
        if (
            not m
            or m.group(0) == "["
            or (open_end and m.end() >= len(head) and not m.group(0).endswith("]"))
        ):
            break
        keys[i] = m.group(0)
        pos = _SKIP_RE.match(head, m.end()).end()
    return keys[0], keys[1]


def load_patterns() -> list[OldPattern]:
    out: list[OldPattern] = []
    with open(HERE / "old_lines.tsv", encoding="utf-8") as fh:
        next(fh)
        for row in fh:
            event, fixed, pattern = row.rstrip("\n").split("\t")
            pairs = dict(v.split("=", 1) for v in fixed.split())
            coded = pattern.startswith("@")
            parts = _split_pattern(pattern)
            weight = sum(len(p[0]) for p in parts)
            convert = tuple((name, kind) for _, name, kind in parts if kind in _CONVERT)
            regex = None if coded else compile_pattern(pattern)
            out.append(OldPattern(event, pairs, pattern, regex, weight, convert))
    return out


def _build_index() -> dict[tuple[str | None, str | None], list[OldPattern]]:
    index: dict[tuple[str | None, str | None], list[OldPattern]] = {}
    for pat in load_patterns():
        if pat.regex is not None:
            index.setdefault(_key(pat.pattern), []).append(pat)
    for bucket in index.values():
        bucket.sort(key=lambda p: -p.weight)
    return index


_INDEX = _build_index()


def _match_table(body: str) -> tuple[str, dict[str, str]] | None:
    first = _TOKEN_RE.match(body)
    if not first:
        return None
    t1 = first.group(0)
    second = _TOKEN_RE.match(body, _SKIP_RE.match(body, first.end()).end())
    t2 = second.group(0) if second else None
    keys = [(t1, t2), (t1, None), (None, None)] if t2 is not None else [(t1, None), (None, None)]
    for key in keys:
        for pat in _INDEX.get(key, ()):
            m = pat.regex.match(body)
            if m:
                got = {k: v for k, v in m.groupdict().items() if v is not None}
                for name, kind in pat.convert:
                    got[name] = _CONVERT[kind](got[name])
                return pat.event, {**pat.fixed, **got}
    return None


# ---------------------------------------------------------------- packet line

#: source label of an old packet line -> (event, `via` word); what the node sends or makes is tx.pkt
_VIA = {
    "[LOG]": ("rx.pkt", "log"),
    "MH-LoRa": ("rx.pkt", "mh"),
    "RX-LoRa": ("rx.pkt", "rf"),
    "RX-LoRa2": ("rx.pkt", "rf2"),
    "RX-UDP": ("rx.pkt", "udp"),
    "TX-LoRa": ("tx.pkt", "rf"),
    "TX-Lora": ("tx.pkt", "rf"),
    "TX-UDP": ("tx.pkt", "udp"),
}
_SENT_PREFIXES = ("TX-", "NEW-", "KISS-")


def _via(label: str) -> tuple[str, str]:
    known = _VIA.get(label)
    if known:
        return known
    event = "tx.pkt" if label.startswith(_SENT_PREFIXES) else "rx.pkt"
    return event, label.strip("[]").lower().replace("-", "_")


_PKT_RE = re.compile(
    r"(?:\[MESHu\]\.\.\.)?+(?P<via>\[LOG\]|[A-Za-z][A-Za-z0-9_\-]{0,30}+):?+ ++(?P<len>\d{3}) (?P<type>.) "
    r"x(?P<msg>[0-9A-Fa-f]{8}) H(?P<hop>[0-9A-Fa-f]{2})(?![0-9A-Fa-f])"
)
#: pre-4.35p ACK print: type as two hex digits, ':' behind the source label
_OLD_ACK_RE = re.compile(
    r"(?P<via>\[LOG\]|[A-Za-z][A-Za-z0-9_\-]{0,30}+): (?P<type>[0-9A-F]{2}) (?P<msg>[0-9A-F]{8}) "
    r"(?P<hop>[0-9A-F]{2})(?: (?P<ack>[0-9A-F]{8}))?+ (?P<flags>[0-9A-F]{2})"
    r"(?: (?P<flags2>[0-9A-F]{2}))?+\s*+\Z"
)
_ACK_REST_RE = re.compile(
    r"(?: x(?P<ack>[0-9A-Fa-f]{8}) (?P<flags>[0-9A-Fa-f]{2}) (?P<flags2>[0-9A-Fa-f]{2})"
    r"| (?P<b6>[0-9A-Fa-f]{2}))\s*+\Z"
)
_TAIL_RE = re.compile(
    r"(?: RSSI:(?P<rssi>-?\d++))?+(?: SNR:(?P<snr>-?\d++))?+(?: DUP:(?P<dupflag>[nd]))?+"
    r"(?: OWN:(?P<own>[-e]))?+(?: t=(?P<ms>\d++))?+\s*+\Z"
)
#: a tail starts with the first of its values that is there
_TAIL_STARTS = (" RSSI:", " SNR:", " DUP:", " OWN:", " t=")
_FLAGS_RE = re.compile(r" S(?P<srv>\d) T(?P<track>\d) M(?P<mesh>[0-9A-Fa-f]{2}) ?+")
_TRAILER_RE = re.compile(
    r" HW:(?P<hw>\d++) MOD:(?P<mod>[0-9A-Fa-f]/\d++)(?: FCS:(?P<fcs>[0-9A-Fa-f]{4}))?+"
    r"(?: FW:(?P<fw>\d++):(?P<fwsub>.))?+(?: LH:(?P<lh>[0-9A-Fa-f]{2}))?+\s*+\Z"
)


def _packet(body: str) -> tuple[str, dict[str, str], bool] | None:
    """(event, raw values, broken) of a packet line, None if `body` is none."""
    m = _PKT_RE.match(body)
    if not m:
        m = _OLD_ACK_RE.match(body)
        if not m:
            return None
        got = {k: v for k, v in m.groupdict().items() if v is not None}
        event, got["via"] = _via(got["via"])
        got["len"] = "12" if "ack" in got else "7"
        got["type"] = chr(int(got["type"], 16))
        return event, got, False
    got = m.groupdict()
    event, got["via"] = _via(got["via"])
    got["len"] = str(int(got["len"]))
    rest = body[m.end() :]
    for start in _TAIL_STARTS:
        at = rest.rfind(start)
        if at >= 0 and (tail := _TAIL_RE.match(rest, at)):
            got.update({k: v for k, v in tail.groupdict().items() if v is not None})
            rest = rest[:at]
            break
    if got["type"] == "A":
        ack = _ACK_REST_RE.match(rest)
        if not ack:
            return event, got, True
        parts = {k: v for k, v in ack.groupdict().items() if v is not None}
        if "b6" in parts:
            parts["flags"] = parts.pop("b6")
        got.update(parts)
        return event, got, False

    flags = _FLAGS_RE.match(rest)
    if not flags:
        got["text"] = rest.strip()
        return event, got, True
    got.update(flags.groupdict())
    main = rest[flags.end() :]
    broken = True
    at = main.rfind(" HW:")
    if at >= 0 and (trailer := _TRAILER_RE.match(main, at)):
        # a blank sub version is "none"; two quoted values would not fit a new line
        got.update({k: v for k, v in trailer.groupdict().items() if v and v != " "})
        main = main[:at]
        broken = False
    path, sep, after = main.partition(">")
    at = after.find(got["type"])
    if not sep or at < 0:
        got["text"] = main
        return event, got, True
    got["src"], _, relays = path.partition(",")
    if relays:
        got["path"] = relays
    got["dst"] = after[:at]
    got["text"] = after[at + 1 :]
    return event, got, broken


# ---------------------------------------------------------------- [NBR]|...

#: kind -> (field names, how many of them must be there)
NBR_FIELDS: dict[str, tuple[str, int]] = {
    "EDGE": ("up src dst type rssi cnt snr", 6),
    "ME": ("up src type rssi cnt snr", 5),
    "CUT": ("up ntok kept path", 4),
    "DROP": ("up why path", 3),
    "EVICT": ("up idx old new", 4),
    "EVICT-E": ("up src dst", 3),
    "EVICT-H": ("up old new", 3),
    "EVICT-X": ("up old new", 3),
    "POS": ("up call lat lon mesh hw", 6),
    "SNAP": ("up call rows maxrows cells", 5),
    "ROW": ("up idx call rowflags age hearers verdict meshneed", 7),
    "ENDSNAP": ("up", 1),
    "NEED": ("up msg type class need alone slot inferred", 7),
    "CANCEL?": ("up msg type relayer before after inferred", 6),
    "CANCEL": ("up msg type relayer before after inferred", 6),
    "REFUSE": ("up msg type relayer alone", 5),
    "SYM": ("up msg role stn ref snr", 6),
    "ECHO": ("up msg first second", 4),
    "GW": ("up call set why", 4),
    "CHECK": ("up rows edges extra missing bad dup_edges", 7),
    "RPT": ("up src stn snr res", 5),
    "RPTSUM": ("up src heard k full applied", 6),
    "RPTTX": ("up len text", 3),
}


def _nbr(body: str) -> tuple[dict[str, str], bool]:
    kind, *fields = body[len("[NBR]|") :].split("|")
    got = {"kind": kind}
    spec = NBR_FIELDS.get(kind)
    if spec is None:
        got["text"] = "|".join(fields)
        return got, not fields
    names, need = spec[0].split(), spec[1]
    if kind == "DROP" and len(fields) > 1 and fields[1] in ("RPT", "SYMBUF"):
        names = ["up", "why", "src" if fields[1] == "RPT" else "n"]
    got.update(zip(names, fields))
    if len(fields) > len(names):
        got["text"] = "|".join(fields[len(names) :])
    return got, len(fields) < need


# ---------------------------------------------------------------- new format

_NEW_RE = re.compile(
    r"~1 (?P<uptime>\d{1,12}+\.\d{3}) (?P<number>\d{1,5}+) (?P<level>[EWID]) "
    r"(?P<event>[a-z0-9_]{1,32}+\.[a-z0-9_]{1,32}+)(?= |\Z)",
    re.ASCII,
)
_NAME_RE = re.compile(r"([A-Za-z0-9_]{1,40}+)=")
_QUOTED_RE = re.compile(r'"((?:[^"\\]++|\\.)*+)"[ \t]*+\Z')
#: a run of `\xNN` is the UTF-8 bytes of the characters it stands for
_ESCAPE_RE = re.compile(r"((?:\\x[0-9A-Fa-f]{2})++)|\\(.)")


def _unescaped(m: re.Match[str]) -> str:
    if m[1] is None:
        return m[2]
    return bytes.fromhex(m[1].replace("\\x", "")).decode("utf-8", "replace")


def _unescape(text: str) -> str:
    return _ESCAPE_RE.sub(_unescaped, text)


def _new(line: Line, body: str, version: int) -> None:
    line.format, line.version = "new", version
    if version != 1:
        return
    head = _NEW_RE.match(body)
    if not head or int(head["number"]) >= NUMBER_MOD:
        line.broken = True
        return
    line.uptime = float(head["uptime"])
    line.number = int(head["number"])
    line.level = head["level"]
    line.event = head["event"]
    raw: dict[str, str] = {}
    pos, end = head.end(), len(body)
    while pos < end:
        pos += 1  # the single blank
        name = _NAME_RE.match(body, pos)
        if not name:
            line.broken = pos < end
            break
        pos = name.end()
        if body.startswith('"', pos):
            quoted = _QUOTED_RE.match(body, pos)
            if quoted:
                raw[name[1]] = _unescape(quoted[1])
            else:
                line.broken = True
            break
        stop = body.find(" ", pos)
        stop = end if stop < 0 else stop
        raw[name[1]] = body[pos:stop]
        pos = stop
    line.values = _typed(line.event, raw)


# ---------------------------------------------------------------- one line

#: The marker of a new line, alone or behind a recorder stamp: up to 48 characters out of digits,
#: blanks, tabs and `:.,+-/TZ[]`, the last one a blank or tab (docs/log-format.md, section 2), or
#: the raw terminal stamp `[20689.05h.55m.30s.813] `, or `12.345 R ` of
#: tools/bench/relay_latency_bench.py (R and S: which of its two nodes). Other letters of a log
#: line end the stamp, so a `~1` inside an old line is never a marker.
_NEW_START_RE = re.compile(
    r"(?P<stamp>(?:(?:\d{1,12}+\.\d{1,9}+ [SR]|[0-9 \t:.,+\-/TZ\[\]]{0,47}"
    r"|\[\d++\.\d++h\.\d++m\.\d++s\.\d++\])[ \t])?+)"
    r"~(?P<version>\d{1,3}+)(?= |\Z)",
    re.ASCII,
)
#: recorder stamps in front of old lines
_PREFIX_RE = re.compile(
    r"(?:\[?\d{4}-\d{2}-\d{2}[ T]\d{2}:\d{2}:\d{2}(?:\.\d{1,9}+)?+(?:Z|[+-]\d\d:?\d\d)?+\]?"
    r"|\[\d++\.\d++h\.\d++m\.\d++s\.\d++\]"
    # bench recorders: time of day with fraction, or seconds since start before a node time
    r"|\d\d:\d\d:\d\d\.\d{1,9}+|\d\d:\d\d:\d\d(?:[ \t]++\[\d\])?+(?=[ \t]++\d\d:\d\d:\d\d )"
    r"|\d{1,12}+\.\d{1,9}+(?:[ \t]++[SR])?+(?=[ \t]++\d\d:\d\d:\d\d ))[ \t]*+"
)
_NODE_TIME_RE = re.compile(r"(\d\d:\d\d:\d\d)(?:\.\d{1,3}+)?+[ ;]*+")
_TAG_RE = re.compile(r"\[(?!LOGGER\])[A-Z][A-Za-z0-9 _\-]{0,20}+\]")


def parse_line(text: str) -> Line:
    """One line, never raises."""
    if not isinstance(text, str):
        text = bytes(text).decode("utf-8", "replace") if isinstance(text, bytes) else ""
    line = Line(text.rstrip("\r\n"))
    body = line.raw
    if m := _NEW_START_RE.match(body):
        line.prefix = m["stamp"]
        _new(line, body[len(line.prefix) :], int(m["version"]))
        return line
    if m := _PREFIX_RE.match(body):
        line.prefix = m[0]
        body = body[m.end() :]
    body = body.strip()
    if m := _NODE_TIME_RE.match(body):
        line.node_time = m[1]
        body = body[m.end() :]
    if not body:
        return line
    if len(body) <= MAX_LINE:
        found: tuple[str, dict[str, str], bool] | None = None
        if body.startswith("[NBR]|"):
            got, broken = _nbr(body)
            found = ("nbr.rec", got, broken)
        elif packet := _packet(body):
            found = packet
        elif hit := _match_table(body):
            found = (*hit, False)
        if found:
            line.format = "old"
            line.event, raw, line.broken = found
            line.values = _typed(line.event, raw)
            line.level = EVENTS[line.event].level
            return line
    if line.node_time or _TAG_RE.match(body):
        line.format = "old"
    return line


# ---------------------------------------------------------------- a whole log


def open_log(path: str | Path):
    """Text handle on a log, gzip or plain; undecodable bytes survive a rewrite."""
    opener = gzip.open if str(path).endswith(".gz") else open
    return opener(path, "rt", encoding="utf-8", errors="surrogateescape", newline="\n")


def _clock(value: Value) -> datetime | None:
    try:
        return datetime.fromisoformat(str(value).rstrip("Z"))
    except ValueError:
        return None


class Sequence:
    """Lost lines, reboots and late lines of one node, from running number and uptime."""

    def __init__(self) -> None:
        self.last: tuple[int, float] | None = None  # of the newest line
        self.missing: set[int] = set()  # numbers counted as lost, the latest ones

    def step(self, number: int, uptime: float) -> tuple[int, bool, bool]:
        """(lines lost just before, the node restarted, the line is a late one)."""
        if self.last is None:
            self.last = (number, uptime)
            return 0, False, False
        newest, up = self.last
        step = (number - newest) % NUMBER_MOD
        back = -step % NUMBER_MOD
        if (
            0 < back <= REORDER_NUMBERS
            and number in self.missing
            and 0 <= round(up - uptime, 3) <= REORDER_S
        ):
            self.missing.discard(number)
            return 0, False, True
        self.last = (number, uptime)
        if uptime < up or step > NUMBER_MOD // 2:
            self.missing.clear()
            return 0, True, False
        self.missing = {n for n in self.missing if (number - n) % NUMBER_MOD <= REORDER_NUMBERS}
        self.missing |= {
            (number - k) % NUMBER_MOD for k in range(1, min(step, REORDER_NUMBERS + 1))
        }
        return max(step - 1, 0), False, False


def read_log(source: str | Path | Iterable[str]) -> Iterator[Line]:
    """Stream a log: parsed lines with `gap`, `reboot`, `late` and `wall` for new lines."""
    if isinstance(source, str | Path):
        with open_log(source) as fh:
            yield from read_log(fh)
        return
    sequence = Sequence()
    boot: datetime | None = None
    for text in source:
        line = parse_line(text)
        if line.number is not None:
            line.gap, line.reboot, line.late = sequence.step(line.number, line.uptime)
            if line.reboot:
                boot = None
            if line.event == "sys.clock" and (now := _clock(line.values.get("time", ""))):
                try:
                    boot = now - timedelta(seconds=line.uptime)
                except OverflowError:
                    boot = None
            if boot is not None:
                try:
                    line.wall = boot + timedelta(seconds=line.uptime)
                except OverflowError:
                    line.wall = None
        yield line
