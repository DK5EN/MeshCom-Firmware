"""Translate `~1` lines back into the old log lines, so that old tools keep their patterns.

Everything that is not a complete version 1 line passes through unchanged. A new line becomes
the old line with the same content, taken from `old_lines.tsv` (packet lines and `[NBR]|...`
are written by code, in the layout of the current firmware). The recorder's host stamp stays
in front; the node time is rebuilt from `sys.clock` plus the uptime, the old millis stamp from
the uptime. A translated line never holds a character that ends a line. Where a line that the
log tools read lacks a number, it gets a zero. An event without an old counterpart is dropped
and counted. A few events stand for several old lines (the send queue entry, a refused relay):
`old_text` then returns them joined with `\n`.

Contract: docs/campaign-log-format-20261222.md, section "Translation back (1b)".
"""

from __future__ import annotations

import csv
import gzip
import re
from collections import Counter
from collections.abc import Iterable, Iterator
from dataclasses import dataclass
from functools import lru_cache
from pathlib import Path

from . import reader
from .reader import (
    EVENTS,
    NBR_FIELDS,
    UPTIME_NAME,
    Line,
    OldPattern,
    Sequence,
    Value,
    convert_value,
    parse_line,
)
from .writer import CONTROLS, MARKED_RELAY, escape_char

_SORTING = Path(__file__).resolve().parents[2] / "docs" / "log-format-sorting.tsv"
_DAY_S = 86400
_MONTHS = "Jan Feb Mar Apr May Jun Jul Aug Sep Oct Nov Dec".split()

#: old lines that the firmware starts with the node time: (start of the body, separator)
_TIMED: tuple[tuple[str, str], ...] = (
    ("[LOG] ", " "),
    ("[NEW-UDP]", " "),
    ("[LO-APRS]", " "),
    ("TX-APRS:", " "),
    ("[POS]...sendPostion", " "),
    ("[POSINFO]", " "),
    ("[ANALOG]", " "),
    ("[LoRa]...Receive Timeout", " "),
    ("[CONF] received from server", " "),
    ("[BEAT] Heartbeat from server", " "),
    ("[UDP] sending Heartbeat", " "),
    ("[MAIN] ", " "),
    ("WEBServer Password", " "),
    ("[WIFI]..WiFi ", " "),
    ("ACK to Phone", " "),
    ("ACK from LoRa GW", " "),
    ("This packet to mesh", " "),
    ("[TEMP];", ";"),
    ("[HEAP]C", ";"),
)


#: wildcards that are a constant in the firmware: text in front of the placeholder -> constant
_CONSTANT: dict[str, str] = {"ms (>": "50", " (>": "50"}

#: what a value may not put raw into a translated line (a tab ends no line)
_RAW_RE = re.compile(rf"(?!\t)[{CONTROLS}]")

#: the line families tools/loganalyse.sh, berglog.py, soakstatus.py and nbrlog.py read: one of
#: them is written with a placeholder for a missing number rather than not at all
_READ_BY_TOOLS = (
    "[LOG] ",
    "[MC-DBG] ",
    "[MC-SM] ",
    "[MC-WARN] ",
    "[MC-WDT] ",
    "[HEAP]",
    "[GW];",
    "[ETH];",
    "[WIFI]",
    "[INSTR-",
)
#: of those, the ones the tools count: with a placeholder they still beat a shorter wording
_SAYS_MORE = ("[LOG] ", "[GW];")


@dataclass(slots=True)
class _Row:
    pattern: OldPattern
    parts: list[tuple[str, str | None, str | None]]
    captured: frozenset[str]
    wild: int  # wildcards whose content is lost (the node time is not one)
    current: bool = False

    def covers(self, names: frozenset[str]) -> int:
        """How many of these values the line says."""
        return len((self.captured | self.pattern.fixed.keys()) & names)


def _value_text(value: Value) -> str:
    if isinstance(value, list):
        return ",".join(str(v) for v in value)
    if isinstance(value, float):
        out = repr(value)
        return f"{value:.9f}" if "e" in out else out
    return str(value)


def _as_old(value: Value, kind: str | None) -> str | None:
    """The text a placeholder of this type had, None if the value cannot be one."""
    text = _value_text(value)
    if kind == "byte":
        return f"{ord(text):02X}" if len(text) == 1 else text
    if kind == "x2":
        return f"{int(text):02X}" if text.isdigit() else None
    if kind == "dump":
        if not re.fullmatch(r"(?:[0-9A-Fa-f]{2})*", text):
            return None
        return " ".join(text[i : i + 2] for i in range(0, len(text), 2))
    if kind == "slug":  # the original spelling is gone; part names are upper case
        return text.upper().replace("_", " ")
    if kind == "cdate":
        m = re.fullmatch(r"(\d{4})-(\d\d)-(\d\d)", text)
        if not m or not 1 <= int(m[2]) <= 12:
            return None
        return f"{_MONTHS[int(m[2]) - 1]} {int(m[3]):2d} {m[1]}"
    if kind and not re.fullmatch(reader._TYPED[kind], text):
        return None
    return text


_PRINTF_RE = re.compile(r"%[-+ #0]*\d*(?:\.\d+)?(?:l|ll|h|z)?[diouxXfFeEgGcsp]")


def _current_wordings() -> dict[str, list[re.Pattern[str]]]:
    """event -> the lines the current firmware prints for it, as far as the source says."""
    out: dict[str, list[re.Pattern[str]]] = {}
    if not _SORTING.is_file():
        return out
    with open(_SORTING, encoding="utf-8") as fh:
        for row in csv.DictReader(fh, delimiter="\t", quoting=csv.QUOTE_NONE):
            if row["verdict"] not in ("keep", "merge"):
                continue
            text = (row["old_text"] or "").replace("\\n", "").strip()
            text = re.sub(r"^%s[ ;]*+(?=\[)", "", text)  # the node time
            pieces = [p.replace("%%", "%") for p in _PRINTF_RE.split(text)]
            if sum(len(p) for p in pieces) < 4 or text.startswith("<"):
                continue
            regex = r"[^%]*?".join(re.escape(p) for p in pieces)
            out.setdefault(row["new_event"], []).append(re.compile(regex))
    return out


def _sample(parts: list[tuple[str, str | None, str | None]]) -> str:
    fill = {"char": "a", "slug": "a", "cdate": "Jan  1 2026"}
    return "".join(lit + (fill.get(kind or "", "11") if name else "") for lit, name, kind in parts)


def _is_heap_time(parts: list[tuple[str, str | None, str | None]]) -> bool:
    """`{*:int}:{*:int}:{*:int}` is the node time."""
    return [(n, k) for _, n, k in parts[:3]] == [("*", "int")] * 3


@lru_cache(maxsize=1)
def _rows() -> dict[str, list[_Row]]:
    wordings = _current_wordings()
    out: dict[str, list[_Row]] = {}
    for pat in reader.load_patterns():
        if pat.regex is None:
            continue
        parts = reader._split_pattern(pat.pattern)
        names = [name for _, name, _ in parts if name]
        sample = _sample(parts).strip()
        current = any(r.fullmatch(sample) for r in wordings.get(pat.event, ()))
        captured = frozenset(n for n in names if n != "*")
        out.setdefault(pat.event, []).append(
            _Row(pat, parts, captured, 0 if _is_heap_time(parts) else names.count("*"), current)
        )
    return out


#: the wording to write where the others name the same fact: tools count these lines, or the
#: others add words that no value backs. The loop gap comes with blanks, as a node prints it by
#: default (printfdeb removes the ';'); tools/berglog.py matches only that form.
_PREFERRED = frozenset(
    {
        "OnTXDone",
        "[DATA]...{text}",
        "[MC-DBG] CAD_SCAN result={rc:int}",
        "[AUDIO];err;missing;{file}",  # tools/bench/tdeck_harness.py asserts it
        "[INSTR-LOOP] gap ms {gap_ms:int} in {in} section_ms {section_ms:int} sections_ms {sections_ms:int}",
    }
)


def _searched_rank(pattern: str) -> int:
    """`[LOG]` (the operator's standard log), the preferred wordings, the debug markers, rest."""
    if pattern.startswith("[LOG] "):
        return 0
    if pattern in _PREFERRED:
        return 1
    return 2 if pattern.startswith(("[MC-DBG] ", "[MC-SM] ")) else 3


def _rank(row: _Row, given: frozenset[str]) -> tuple[int, int, int, bool, int, int]:
    """Most values covered; where one fact has several wordings, the one the tools search for;
    then the one that names a value in its words (`[RING] full`), the current firmware's wording,
    the fewest wildcards and the most literal text."""
    return (
        -row.covers(given),
        _searched_rank(row.pattern.pattern),
        -len(row.pattern.fixed),
        not row.current,
        row.wild,
        -row.pattern.weight,
    )


@lru_cache(maxsize=4096)
def _candidates(event: str, names: frozenset[str], derived: bool) -> tuple[_Row, ...]:
    """Rows that can be filled from these names, the best one first. A millis stamp that was
    only `derived` from the uptime can fill a row, but does not count for it."""
    given = names - {UPTIME_NAME} if derived else names
    fits = [
        r for r in _rows().get(event, ()) if r.captured <= names and r.pattern.fixed.keys() <= names
    ]
    return tuple(sorted(fits, key=lambda r: _rank(r, given)))


def _placeholder(name: str, kind: str | None) -> str | None:
    """A neutral word for a missing value, None where there is none. Never for a measured value
    or a counter: a tool would take the zero for a reading, so such a line is dropped and counted.
    """
    if name == "tag":
        return "mon"
    return "0" if name in ("ferr", "slot") and kind in ("int", "num") else None


@lru_cache(maxsize=4096)
def _partial(event: str, names: frozenset[str], derived: bool) -> tuple[_Row, ...]:
    """The lines the tools read that lack only values with a placeholder, the best one first."""
    given = names - {UPTIME_NAME} if derived else names
    fits = []
    for row in _rows().get(event, ()):
        missing = row.captured - names
        if (
            not missing
            or not row.pattern.pattern.startswith(_READ_BY_TOOLS)
            or not row.pattern.fixed.keys() <= names
            # a line that says neither what it is nor most of its values would be invented
            or not (row.pattern.fixed or len(row.captured & given) >= len(missing))
            or any(
                _placeholder(name, kind) is None for _, name, kind in row.parts if name in missing
            )
        ):
            continue
        fits.append(row)
    return tuple(sorted(fits, key=lambda r: _rank(r, given)))


def _fill(row: _Row, values: dict[str, Value], clock: str) -> str | None:
    kinds = EVENTS[row.pattern.event].values
    for name, want in row.pattern.fixed.items():
        if values[name] != convert_value(kinds.get(name), want):
            return None
    out: list[str] = []
    is_time = _is_heap_time(row.parts)
    stars = 0
    for i, (lit, name, kind) in enumerate(row.parts):
        out.append(lit)
        if name is None:
            break
        if name == "*":
            # `{*:int}:{*:int}:{*:int}` is the node time; other wildcards carried nothing
            if is_time and stars < 3:
                out.append(clock.split(":")[stars])
            else:
                known = next((v for k, v in _CONSTANT.items() if lit.endswith(k)), None)
                if lit.endswith("ms p") and "prio" in values:  # `[MC-PRIO] p3_.. p3_..`
                    known = str(values["prio"])
                if known is None and kind in ("int", "num", "hex"):
                    known = "0"
                if known is None:  # empty only where the pattern still matches without it
                    at_end = i + 2 == len(row.parts) and not row.parts[i + 1][0]
                    known = "" if at_end and not lit.endswith((" ", ";")) else "?"
                out.append(known)
            stars += 1
            continue
        text = _as_old(values[name], kind) if name in values else _placeholder(name, kind)
        if text is None:
            return None
        if kind == "dump" and text and row.parts[i + 1][1]:
            text += " "
        out.append(text)
    body = "".join(out)
    if body.startswith("[LoRa]...Received packet: "):  # printed in pieces, with tabs
        body = body.replace("RSSI: ", "RSSI:\t\t").replace("SNR: ", "SNR:\t\t")
        body = body.replace("Frequency error: ", "Frequency error:\t")
    return body


def _num(value: Value, width: int) -> str:
    return f"{value:0{width}d}" if isinstance(value, int) else str(value)


def _via_label(via: str, kind: str) -> str:
    """The source label as the firmware passes it, with its trailing blanks."""
    fixed = {"log": "[LOG]", "mh": "MH-LoRa", "rf2": "RX-LoRa2"}
    if via in fixed:
        return fixed[via]
    if via == "udp":
        return "RX-UDP " if kind == "rx.pkt" else "TX-UDP  "
    if via == "rf":
        return "RX-LoRa" if kind == "rx.pkt" else "TX-LoRa "
    return via.upper().replace("_", "-")


_TAIL = (("rssi", "RSSI:"), ("snr", "SNR:"), ("dupflag", "DUP:"), ("own", "OWN:"))


def _packet(event: str, v: dict[str, Value], derived: bool) -> str | None:
    if not {"via", "type", "msg", "len", "hop"} <= v.keys():
        return None
    label = _via_label(str(v["via"]), event)
    ack = v["type"] == "A" and ("flags" in v or "ack" in v)
    if ack and label == "TX-LoRa ":
        label = "TX-Lora "
    head = f"{label} {_num(v['len'], 3)} {v['type']} x{v['msg']} H{v['hop']}"
    tail = "".join(f" {word}{_value_text(v[name])}" for name, word in _TAIL if name in v)
    if UPTIME_NAME in v and (tail or not derived):
        tail += f" t={v[UPTIME_NAME]}"
    if ack:
        if "ack" not in v:
            return f"{head} {v['flags']}{tail}"
        flags = " ".join(str(v[k]) for k in ("flags", "flags2") if k in v)
        return f"{head} x{v['ack']} {flags}{tail}"
    if not v.keys() & {"srv", "track", "mesh", "src", "dst"}:
        return head + (f" {v['text']}" if "text" in v else "") + tail
    if not {"srv", "track", "mesh"} <= v.keys():
        return None
    head += f" S{v['srv']} T{v['track']} M{v['mesh']} "
    if "src" in v and "dst" in v:
        path = _value_text(v.get("path", []))
        head += f"{v['src']}{',' if path else ''}{path}>{v['dst']}{v['type']}"
    head += str(v.get("text", ""))
    if "hw" in v:
        head += f" HW:{_num(v['hw'], 2)}"
    if "mod" in v:
        head += f" MOD:{v['mod']}"
    if "fcs" in v:
        head += f" FCS:{v['fcs']}"
    if "fw" in v:
        head += f" FW:{_num(v['fw'], 2)}:{v.get('fwsub', ' ')}"
    if "lh" in v:
        head += f" LH:{v['lh']}"
    return head + tail


def _nbr(v: dict[str, Value]) -> str | None:
    if "kind" not in v:
        return None
    kind = str(v["kind"])
    out = ["[NBR]", kind]
    spec = NBR_FIELDS.get(kind)
    if spec:
        names = spec[0].split()
        if kind == "DROP" and str(v.get("why")) in ("RPT", "SYMBUF"):
            names = ["up", "why", "src" if v["why"] == "RPT" else "n"]
        last = max((i for i, name in enumerate(names) if name in v), default=-1)
        for name in names[: last + 1]:
            if name not in v:  # keep the fields behind it in their places
                if EVENTS["nbr.rec"].values.get(name) in ("int", "float"):
                    return None
                out.append("")
                continue
            value = v[name]
            if name in ("lat", "lon") and isinstance(value, int | float):
                out.append(f"{value:.5f}")
            else:
                out.append(_value_text(value))
    if "text" in v and not (spec and "text" in spec[0].split()):
        out.append(str(v["text"]))
    return "|".join(out)


def _side(
    event: str,
    captured: set[str],
    values: dict[str, Value],
    fixed: str | None = None,
    clock: str = "00:00:00",
    start: str = "",
) -> str | None:
    """One more line for this event: the row that says exactly these values."""
    for row in _rows().get(event, ()):
        if (
            row.captured == captured
            and row.pattern.pattern.startswith(start)
            and (fixed is None or row.pattern.fixed == {"res": fixed})
        ):
            if (body := _fill(row, values, clock)) is not None:
                return body
    return None


#: Events that replaced several old lines at once: what an event must carry to be one of them, and
#: the lines it stands for, each as (the values it says, how it starts). A line whose values the
#: event lacks is left out. Converted old recordings carry the values of one line each.
_JOINED: dict[str, tuple[frozenset[str], tuple[tuple[frozenset[str], str], ...]]] = {
    "gps.fix": (
        frozenset({"fix", "utc"}),
        (
            (frozenset({"fix", "sats", "hdop"}), "[GPS ]...fix"),
            (frozenset({"utc", "date"}), "[GPS ]...Time"),
            (frozenset({"lat", "lon", "alt"}), "[GPS ]...position"),
        ),
    ),
    "tx.gate": (
        frozenset({"from", "qlen"}),
        (
            (frozenset({"rc"}), "[MC-SM]"),
            (frozenset({"qlen", "cad_attempt"}), "[MC-DBG]"),
        ),
    ),
    "radio.util": (
        frozenset({"util", "onrx_max_ms"}),
        (
            (frozenset({"rx_ms", "tx_ms", "util"}), "[MC-DBG]"),
            (frozenset({"onrx_max_ms", "warn", "limit_ms"}), "[MC-DBG]"),
        ),
    ),
    "eth.state": (
        frozenset({"ip", "gw"}),
        (
            (frozenset({"ip"}), "Ethernet.localIP"),
            (frozenset({"ip"}), "My IP"),
            (frozenset({"gw"}), "Default GW"),
            (frozenset({"dns"}), "DNS address"),
        ),
    ),
}


def _joined(line: Line, clock: str) -> list[str | None] | None:
    needs, parts = _JOINED.get(line.event, (frozenset(), ()))
    if not needs or not needs <= line.values.keys():
        return None
    return [
        _side(line.event, set(names), line.values, clock=clock, start=start)
        for names, start in parts
        if names <= line.values.keys()
    ]


def _old_lines(line: Line, clock: str) -> list[str]:
    """The old lines of one event."""
    body = _body(line, clock)
    if body is None:
        return []
    out = _joined(line, clock) or [body]
    values = line.values
    if line.event == "sys.heap" and {"free", "psram", "tag"} <= values.keys():
        # one event, two old lines: the PSRAM figure had its own (bench/heap_idle.py reads it)
        out.append(_side("sys.heap", {"psram", "tag"}, values, clock=clock, start="[PSRM]"))
    elif line.event == "ring.add" and {"queued", "msg"} <= values.keys():
        if "prio" in values:
            out.append(_side("ring.add", {"slot", "prio"}, values))
        if values.get("rank") not in (None, 0):
            out.append(_side("ring.add", {"slot", "rank", "timing_prio"}, values))
    elif line.event == "relay.queue" and (res := str(values.get("res"))) in MARKED_RELAY:
        # a converted old recording says nomark=1: its marker line, if it had one, is an event
        if "msg" in values and values.get("nomark") != 1:
            out.insert(0, _side("relay.queue", set(), values, res))
    return [_RAW_RE.sub(lambda m: escape_char(m[0]), text) for text in out if text is not None]


def old_text(line: Line, clock: str = "00:00:00") -> str | None:
    """The old line for a parsed new line (no host stamp, no line end), None if there is none.

    `clock` is the node time "HH:MM:SS" at that line; it is used where the old line had one.
    """
    return "\n".join(_old_lines(line, clock)) or None


def _body(line: Line, clock: str) -> str | None:
    event, values = line.event, line.values
    if event == "nbr.rec":
        return _nbr(values)
    if event == "gw.keep" and "text" not in values:
        values = {"ok": 1, **values}  # the firmware writes no other value; berglog counts the line
    derived = UPTIME_NAME not in values and line.uptime is not None
    if derived:  # what millis() said, wrap included
        values = {**values, UPTIME_NAME: round(line.uptime * 1000) % 2**32}
    if event in ("rx.pkt", "tx.pkt"):
        packet = _packet(event, values, derived)
        if packet is not None:
            return f"{clock} {packet}"
    names = frozenset(values)
    body, covered = None, 0
    given = names - {UPTIME_NAME} if derived else names
    for row in _candidates(event, names, derived):
        body = _fill(row, values, clock)
        if body is not None:
            covered = row.covers(given)
            break
    # a placeholder line replaces an exact one only if that one says less of what is there
    for row in _partial(event, names, derived):
        if body is not None and not (
            row.pattern.pattern.startswith(_SAYS_MORE) and row.covers(given) > covered
        ):
            continue
        if (filled := _fill(row, values, clock)) is not None:
            body = filled
            break
    if body is None:
        return None
    for start, sep in _TIMED:
        if body.startswith(start):
            return f"{clock}{sep}{body}"
    return body


class _Clock:
    """Node time of day from `sys.clock` and the uptime. Before the first `sys.clock` of a boot
    it is the recorder's dated stamp, without one `00:00:00`, as the node printed it then."""

    def __init__(self) -> None:
        self.offset: float | None = None
        self.sequence = Sequence()

    def at(self, line: Line) -> str:
        if self.sequence.step(line.number, line.uptime)[1]:  # reboot: the old clock is gone
            self.offset = None
        if line.event == "sys.clock":
            m = re.search(r"(\d\d):(\d\d):(\d\d)", str(line.values.get("time", "")))
            if m:
                self.offset = int(m[1]) * 3600 + int(m[2]) * 60 + int(m[3]) - line.uptime
        if self.offset is None:
            host = line.host_time
            return f"{host:%H:%M:%S}" if host else "00:00:00"
        s = int(self.offset + line.uptime + 0.0005) % _DAY_S
        return f"{s // 3600:02d}:{s // 60 % 60:02d}:{s % 60:02d}"


def dropped_summary(dropped: Counter[str]) -> str:
    """The one line that reports events without an old form."""
    most = ", ".join(f"{k} {v}" for k, v in dropped.most_common(5))
    return f"meshlog: {dropped.total()} events without an old line ({most})"


def one_cr(line: str) -> str:
    """A line split at `\\n`, without the one carriage return in front of it."""
    if line.endswith("\r\n"):
        return line[:-2] + "\n"
    return line.removesuffix("\r")


class ClassicTranslator:
    """One node's lines, one at a time; holds the node clock between them.

    `dropped`, if given, counts per event the new lines that have no old counterpart;
    `sys.clock` is not counted, it only sets the clock.
    """

    def __init__(self, dropped: Counter[str] | None = None) -> None:
        self.dropped = dropped
        self._clock = _Clock()

    def lines(self, line: str) -> list[str]:
        """The old lines for `line`, each with stamp and line end; [] for an event without one.

        Everything that is not a complete version 1 line comes back unchanged. Feed complete
        lines: the start of a cut new line can look complete.
        """
        if "~1 " not in line:
            return [line]
        parsed = parse_line(line)
        if parsed.format != "new" or parsed.version != 1 or parsed.broken or parsed.uptime is None:
            return [line]
        now = self._clock.at(parsed)
        if parsed.event == "sys.clock":
            return []
        bodies = _old_lines(parsed, now)
        if not bodies and self.dropped is not None:
            self.dropped[parsed.event] += 1
        stripped = line.rstrip("\r\n")
        end = line[len(stripped) :]
        between = end or "\n"
        out = [parsed.prefix + body + between for body in bodies]
        if out:
            out[-1] = out[-1][: len(out[-1]) - len(between)] + end
        return out

    def feed(self, line: str) -> str | None:
        """`lines()` as one string, for a reader that searches it; None for no line."""
        return "".join(self.lines(line)) or None


def classic_lines(lines: Iterable[str], dropped: Counter[str] | None = None) -> Iterator[str]:
    """Raw lines in, raw lines out, one at a time; lines keep their line end."""
    translator = ClassicTranslator(dropped)
    for text in lines:
        yield from translator.lines(text)


def open_classic(path: str | Path, dropped: Counter[str] | None = None) -> ClassicLog:
    """A log (plain or .gz) as old text lines, split at `\\n` only, undecodable bytes replaced."""
    return ClassicLog(path, dropped)


class ClassicLog:
    """Line iterator over an opened log; usable with `for` and `with`."""

    def __init__(self, path: str | Path, dropped: Counter[str] | None = None) -> None:
        opener = gzip.open if str(path).endswith(".gz") else open
        self._fh = opener(path, "rt", encoding="utf-8", errors="replace", newline="\n")
        self._lines = map(one_cr, classic_lines(self._fh, dropped))

    def __iter__(self) -> ClassicLog:
        return self

    def __next__(self) -> str:
        return next(self._lines)

    def __enter__(self) -> ClassicLog:
        return self

    def __exit__(self, *exc: object) -> None:
        self.close()

    def close(self) -> None:
        self._fh.close()
