"""LOG-FORMAT-01: the lines a tool reads, always in the old log format.

A tool wraps the line iterator of its own `open()`, so it keeps its encoding and error
handling; old lines pass through unchanged, `~1` lines are translated (tools/meshlog/classic.py).
Lines end at `\\n` only, one `\\r` in front of it is dropped; a text handle is switched to that
before its first read. The node time is rebuilt per call, so wrap one whole file (or one whole
capture) at a time.

    sys.path.insert(0, str(Path(__file__).resolve().parent))  # the path to tools/
    from meshlog_input import classic_lines

A live reader holds one `ClassicTranslator` per node and hands every complete line to `feed()`
before its patterns run; the raw log file keeps the line as the node sent it. A reader that can
see a line before its end (serial `readline()` with a timeout, raw chunks) passes its bytes
through `split_held()` first, or through a `LineHold`, which also gives up a line that stays
unfinished.

New events without an old line are left out; one summary line on stderr at the end of the
program says how many and which. Needs Python 3.11.
"""

from __future__ import annotations

import sys

if sys.version_info < (3, 11):
    sys.exit(
        "meshlog: reading node logs needs Python 3.11 or newer, this is "
        f"{sys.version_info[0]}.{sys.version_info[1]} (run the tool with `uv run` or a newer python3)"
    )

import atexit
import time
from collections import Counter
from collections.abc import Callable, Iterable, Iterator
from pathlib import Path

from meshlog import classic as _classic
from meshlog.classic import one_cr
from meshlog.reader import MAX_LINE

__all__ = [
    "ClassicTranslator",
    "LineHold",
    "classic_bytes",
    "classic_lines",
    "classic_view",
    "log_lines",
    "split_held",
]

#: a line held back this long without new data is given up
HOLD_S = 2.0

#: input -> what it held without an old form; a file that is read again replaces its count
_dropped: dict[object, Counter[str]] = {}


def _counter(source: object) -> Counter[str]:
    name = getattr(source, "name", source)
    key = name if isinstance(name, str) else object()
    _dropped[key] = Counter()
    return _dropped[key]


@atexit.register
def _report() -> None:
    total: Counter[str] = sum(_dropped.values(), Counter())
    if total:
        print(_classic.dropped_summary(total), file=sys.stderr)


class ClassicTranslator(_classic.ClassicTranslator):
    """`meshlog.classic.ClassicTranslator` that reports at the end of the program what it left
    out. `source` names the input, so that a second pass over it is not counted twice."""

    def __init__(self, dropped: Counter[str] | None = None, source: str | None = None) -> None:
        super().__init__(_counter(source) if dropped is None else dropped)


def classic_lines(lines: Iterable[str], dropped: Counter[str] | None = None) -> Iterator[str]:
    """Raw lines of one whole input in, old lines out, each with its `\\n` if it had one."""
    reconfigure = getattr(lines, "reconfigure", None)
    if reconfigure:  # universal newlines would let a `\r` inside a message start a line
        reconfigure(newline="\n")
    if dropped is None:
        dropped = _counter(lines)
    return map(one_cr, _classic.classic_lines(lines, dropped))


def log_lines(path: str | Path) -> list[str]:
    """A whole UTF-8 log as its raw lines without their ends, split at `\\n` only."""
    with open(path, encoding="utf-8", errors="replace", newline="\n") as fh:
        return [one_cr(line).removesuffix("\n") for line in fh]


def classic_bytes(lines: Iterable[bytes], dropped: Counter[str] | None = None) -> Iterator[bytes]:
    """`classic_lines` for binary readers; bytes that are no new line come back as they were."""
    if dropped is None:
        dropped = _counter(lines)
    text = (raw.decode("utf-8", "surrogateescape") for raw in lines)
    return (
        line.encode("utf-8", "surrogateescape") for line in _classic.classic_lines(text, dropped)
    )


def split_held(data: bytes) -> tuple[bytes, bytes]:
    """(bytes to take now, bytes to keep for the next read).

    A new-format line waits for its line end, because its start alone can look complete. Every
    other unfinished piece is taken at once, as the readers always did. A line is never cut
    in the middle: boot text behind an unfinished line looks the same as words in a radio message.
    """
    cut = data.rfind(b"\n") + 1
    tail = data[cut:]
    if tail.lstrip().startswith(b"~") and len(tail) <= MAX_LINE:
        return data[:cut], tail
    return data, b""


class LineHold:
    """`split_held` for a live reader, which hands in every read, also the empty ones."""

    def __init__(self, clock: Callable[[], float] | None = None) -> None:
        self.held = b""
        self._clock = clock or time.monotonic
        self._since = 0.0

    def push(self, data: bytes) -> tuple[bytes, list[bytes]]:
        """(lines to take now, unfinished lines that are given up). The second ones belong in
        the raw log, each as a line of its own, and nowhere else: their start can look complete.
        """
        if data:
            take, self.held = split_held(self.held + data)
            self._since = self._clock()
            return take, []
        if self.held and self._clock() - self._since >= HOLD_S:
            return b"", [self.flush()]
        return b"", []

    def flush(self) -> bytes:
        """Give up the unfinished line: at the end of the reader and before a reconnect."""
        held, self.held = self.held, b""
        return held


def classic_view(data: bytes) -> bytes:
    """A whole capture buffer as a pattern search should see it; never for the raw log."""
    lines = split_held(data)[0].split(b"\n")
    return b"\n".join(classic_bytes(lines, Counter()))
