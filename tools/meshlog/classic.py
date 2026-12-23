"""Translate `~1` lines back into the old log lines, so that old tools keep their patterns.

Everything that is not a complete version 1 line passes through unchanged. A new line becomes
the old line with the same content, taken from `old_lines.tsv` (packet lines and `[NBR]|...`
are written by code, in the layout of the current firmware). The recorder's host stamp stays
in front; the node time is rebuilt from `sys.clock` plus the uptime. An event without an old
counterpart is dropped and counted.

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
from .reader import EVENTS, NBR_FIELDS, Line, OldPattern, Value, convert_value, parse_line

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


@dataclass(slots=True)
class _Row:
    pattern: OldPattern
    parts: list[tuple[str, str | None, str | None]]
    captured: frozenset[str]
    wild: int  # wildcards whose content is lost (the node time is not one)
    current: bool = False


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
#: others add words that no value backs
_PREFERRED = frozenset({"OnTXDone", "[DATA]...{text}", "[MC-DBG] CAD_SCAN result={rc:int}"})


def _searched_rank(pattern: str) -> int:
    """`[LOG]` (the operator's standard log), the preferred wordings, the debug markers, rest."""
    if pattern.startswith("[LOG] "):
        return 0
    if pattern in _PREFERRED:
        return 1
    return 2 if pattern.startswith(("[MC-DBG] ", "[MC-SM] ")) else 3


@lru_cache(maxsize=4096)
def _candidates(event: str, names: frozenset[str]) -> tuple[_Row, ...]:
    """Rows that can be filled from these names, the best one first."""
    fits = [
        r for r in _rows().get(event, ()) if r.captured <= names and r.pattern.fixed.keys() <= names
    ]
    # most values covered; where one fact has several wordings, the one the tools search for;
    # then the current firmware's wording, the fewest wildcards and the most literal text
    fits.sort(
        key=lambda r: (
            -len(r.captured | r.pattern.fixed.keys()),
            _searched_rank(r.pattern.pattern),
            not r.current,
            r.wild,
            -r.pattern.weight,
        )
    )
    return tuple(fits)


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
        text = _as_old(values[name], kind)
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


def _packet(event: str, v: dict[str, Value]) -> str | None:
    if not {"via", "len", "type", "msg", "hop"} <= v.keys():
        return None
    label = _via_label(str(v["via"]), event)
    ack = v["type"] == "A" and ("flags" in v or "ack" in v)
    if ack and label == "TX-LoRa ":
        label = "TX-Lora "
    head = f"{label} {_num(v['len'], 3)} {v['type']} x{v['msg']} H{v['hop']}"
    tail = ""
    if {"rssi", "snr", "dupflag", "own", "ms"} <= v.keys():
        tail = (
            f" RSSI:{_value_text(v['rssi'])} SNR:{_value_text(v['snr'])}"
            f" DUP:{v['dupflag']} OWN:{v['own']} t={v['ms']}"
        )
    if ack:
        if "ack" not in v:
            return f"{head} {v['flags']}{tail}"
        flags = " ".join(str(v[k]) for k in ("flags", "flags2") if k in v)
        return f"{head} x{v['ack']} {flags}{tail}"
    if not {"srv", "track", "mesh"} <= v.keys():
        return head + (f" {v['text']}" if "text" in v else "") + tail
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
        for name in names:
            if name not in v:
                break
            value = v[name]
            if name in ("lat", "lon") and isinstance(value, int | float):
                out.append(f"{value:.5f}")
            else:
                out.append(_value_text(value))
    if "text" in v and not (spec and "text" in spec[0].split()):
        out.append(str(v["text"]))
    return "|".join(out)


def old_text(line: Line, clock: str = "00:00:00") -> str | None:
    """The old line for a parsed new line (no host stamp, no line end), None if there is none.

    `clock` is the node time "HH:MM:SS" at that line; it is used where the old line had one.
    """
    event, values = line.event, line.values
    body: str | None = None
    if event in ("rx.pkt", "tx.pkt"):
        packet = _packet(event, values)
        if packet is not None:
            return f"{clock} {packet}"
    if event == "nbr.rec":
        return _nbr(values)
    for row in _candidates(event, frozenset(values)):
        body = _fill(row, values, clock)
        if body is not None:
            break
    if body is None:
        return None
    for start, sep in _TIMED:
        if body.startswith(start):
            return f"{clock}{sep}{body}"
    return body


class _Clock:
    """Node time of day from `sys.clock` and the uptime."""

    def __init__(self) -> None:
        self.offset: float | None = None
        self.uptime = 0.0

    def at(self, line: Line) -> str:
        if line.uptime < self.uptime:  # reboot: the old clock is gone
            self.offset = None
        self.uptime = line.uptime
        if line.event == "sys.clock":
            m = re.search(r"(\d\d):(\d\d):(\d\d)", str(line.values.get("time", "")))
            if m:
                self.offset = int(m[1]) * 3600 + int(m[2]) * 60 + int(m[3]) - line.uptime
        s = int((self.offset or 0.0) + line.uptime + 0.0005) % _DAY_S
        return f"{s // 3600:02d}:{s // 60 % 60:02d}:{s % 60:02d}"


def classic_lines(lines: Iterable[str], dropped: Counter[str] | None = None) -> Iterator[str]:
    """Raw lines in, raw lines out, one at a time.

    Lines keep their line end. `dropped`, if given, counts per event the new lines that have no
    old counterpart and are left out; `sys.clock` is not counted, it only sets the clock.
    """
    clock = _Clock()
    for text in lines:
        if "~1 " not in text:
            yield text
            continue
        line = parse_line(text)
        if line.format != "new" or line.version != 1 or line.broken or line.uptime is None:
            yield text
            continue
        now = clock.at(line)
        if line.event == "sys.clock":
            continue
        body = old_text(line, now)
        if body is None:
            if dropped is not None:
                dropped[line.event] += 1
            continue
        yield line.prefix + body + text[len(text.rstrip("\r\n")) :]


def open_classic(path: str | Path, dropped: Counter[str] | None = None) -> ClassicLog:
    """A log (plain or .gz) as old text lines, decoded like `open(path, errors="replace")`."""
    return ClassicLog(path, dropped)


class ClassicLog:
    """Line iterator over an opened log; usable with `for` and `with`."""

    def __init__(self, path: str | Path, dropped: Counter[str] | None = None) -> None:
        opener = gzip.open if str(path).endswith(".gz") else open
        self._fh = opener(path, "rt", encoding="utf-8", errors="replace")
        self._lines = classic_lines(self._fh, dropped)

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
