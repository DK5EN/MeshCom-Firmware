"""Write `~1` lines and rewrite an old recording into the new format."""

from __future__ import annotations

import gzip
import re
from collections.abc import Iterable, Iterator, Mapping
from datetime import datetime, timedelta
from pathlib import Path

from .reader import EVENTS, NUMBER_MOD, Line, Value, read_log

#: a value that cannot stand unquoted
_UNSAFE_RE = re.compile(r'[\x00-\x20\x7f]|\A"')
_ESCAPE_RE = re.compile(r'[\x00-\x1f\x7f"\\]')
CLOCK_INTERVAL_S = 3600.0
CLOCK_STEP_S = 2.0
DAY_S = 86400


def _text(value: Value) -> str:
    if isinstance(value, list):
        return ",".join(str(v) for v in value)
    if isinstance(value, float):
        out = repr(value)
        return f"{value:.9f}" if "e" in out else out
    return str(value)


def _escape(m: re.Match[str]) -> str:
    c = m[0]
    return "\\" + c if c in '"\\' else f"\\x{ord(c):02x}"


def format_line(
    event: str,
    values: Mapping[str, Value],
    uptime: float,
    number: int,
    level: str | None = None,
) -> str:
    """One new line. At most one value can be quoted; it goes to the end of the line."""
    spec = EVENTS.get(event)
    order = list(spec.values) if spec else []
    names = [n for n in order if n in values] + [n for n in values if n not in order]
    texts = {n: _text(values[n]) for n in names}
    unsafe = [n for n in names if _UNSAFE_RE.search(texts[n])]
    quoted = ("text" if "text" in unsafe else unsafe[-1]) if unsafe else None
    if quoted is None and "text" in texts:
        quoted = "text"
    parts = [
        f"~1 {uptime:.3f} {number % NUMBER_MOD}",
        level or (spec.level if spec else "I"),
        event,
    ]
    for name in names:
        if name != quoted:
            parts.append(f"{name}={_UNSAFE_RE.sub('_', texts[name])}")
    if quoted is not None:
        parts.append(f'{quoted}="{_ESCAPE_RE.sub(_escape, texts[quoted])}"')
    return " ".join(parts)


def _seconds(node_time: str) -> int:
    h, m, s = node_time.split(":")
    return int(h) * 3600 + int(m) * 60 + int(s)


def _wall(node_time: str, host: datetime | None) -> str:
    """Node time of day, with the date the recorder's stamp gives."""
    if host is None:
        return node_time
    at = datetime.combine(host.date(), datetime.min.time()) + timedelta(seconds=_seconds(node_time))
    if at - host > timedelta(hours=12):
        at -= timedelta(days=1)
    elif host - at > timedelta(hours=12):
        at += timedelta(days=1)
    return at.isoformat()


class _Synth:
    """Uptime, running number and sys.clock lines for a recording that has none."""

    def __init__(self) -> None:
        self.reboot()

    def reboot(self) -> None:
        self.number = 0
        self.uptime = 0.0
        self.host0: datetime | None = None
        self.node0: int | None = None
        self.node_prev: int | None = None
        self.clock: tuple[float, float] | None = None  # (offset, uptime) last written

    def tick(self, line: Line, host: datetime | None) -> None:
        now = self.uptime + 0.001
        if host is not None:
            self.host0 = self.host0 or host
            now = (host - self.host0).total_seconds()
        elif line.node_time:
            secs = _seconds(line.node_time)
            if self.node0 is None:
                self.node0 = secs
            elif secs < self.node_prev - DAY_S // 2:
                self.node0 -= DAY_S
            self.node_prev = secs
            now = float(secs - self.node0)
        self.uptime = max(self.uptime, now)

    def emit(self, event: str, values: Mapping[str, Value], level: str | None = None) -> str:
        out = format_line(event, values, self.uptime, self.number, level)
        self.number += 1
        return out

    def clock_line(self, line: Line, host: datetime | None) -> str | None:
        if not line.node_time:
            return None
        offset = _seconds(line.node_time) - self.uptime
        if self.clock is not None:
            drift = (offset - self.clock[0] + DAY_S / 2) % DAY_S - DAY_S / 2
            if abs(drift) <= CLOCK_STEP_S and self.uptime - self.clock[1] < CLOCK_INTERVAL_S:
                return None
        self.clock = (offset, self.uptime)
        return self.emit("sys.clock", {"time": _wall(line.node_time, host)}, "I")


def convert_lines(source: str | Path | Iterable[str]) -> Iterator[str]:
    """Old recording in, new one out; lines without an event pass unchanged."""
    synth = _Synth()
    for line in read_log(source):
        if line.format != "old" or not line.event or line.broken:
            yield line.raw
            continue
        if line.event == "sys.boot" and line.raw.endswith("CLIENT SETUP"):
            synth.reboot()
        host = line.host_time
        synth.tick(line, host)
        if clock := synth.clock_line(line, host):
            yield line.prefix + clock
        yield line.prefix + synth.emit(line.event, line.values, line.level)


def convert(old: str | Path, new: str | Path) -> int:
    """Rewrite `old` into `new`, returns the number of lines written."""
    if Path(old).resolve() == Path(new).resolve():
        raise ValueError("old and new are the same file")
    count = 0
    with open_log_for_write(new) as out:
        for text in convert_lines(old):
            out.write(text + "\n")
            count += 1
    return count


def open_log_for_write(path: str | Path):
    opener = gzip.open if str(path).endswith(".gz") else open
    return opener(path, "wt", encoding="utf-8", errors="surrogateescape", newline="\n")
