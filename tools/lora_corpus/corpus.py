"""Walk log files and zip archives, deduplicate repeated captures, stream Frames.

The logs are third-party data. Zip members are streamed through `zipfile` and never written to
disk, so member names cannot escape into the file system.

Deduplication: many files repeat the same capture (a combined log next to daily logs, a 24 h cut
of a 14 day log, overlapping parts). A frame line is dropped when an earlier file already
contributed the identical line at least as many times (multiset union, so a line that really
occurs twice in one capture is kept twice).

Direction rules (src/lora_functions.cpp): `TX-LoRa` is a frame the capturing node sent (own or
relayed); `MH-LoRa` is every frame it heard from another node. Captures that predate those tags
print heard frames as `[LOG] <len> ...`; they count as heard only when the file has no `MH-LoRa`
line, except binary acks, which `MH-LoRa` never prints. `RX-LoRa2` repeats `MH-LoRa` and is
ignored.
"""

from __future__ import annotations

import hashlib
import io
import re
import sys
import zipfile
from collections.abc import Callable, Iterable, Iterator
from dataclasses import dataclass, field
from pathlib import Path

from .parse import (
    DIR_MH,
    KIND_ACK,
    KIND_RXERR,
    Frame,
    day_epoch,
    parse_line,
)

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from meshlog_input import classic_bytes  # noqa: E402

_CANDIDATE_RE = re.compile(rb"(?:[TM][XH]-Lo[Rr]a|\[LOG\] (?:\d|ERR))")
_PUTTY_RE = re.compile(rb"PuTTY log (\d{4})\.(\d{2})\.(\d{2}) ")
_NAME_DATE_RES = (
    re.compile(r"(?<!\d)(20\d{2})-(\d{2})-(\d{2})(?!\d)"),
    re.compile(r"(?<!\d)(20\d{2})(\d{2})(\d{2})(?!\d)(?!-dg0opk)"),
)
_NAME_DMY_RE = re.compile(
    r"(?<!\d)(\d{1,2})(jan|feb|mar|apr|may|jun|jul|aug|sep|oct|nov|dec)(20\d{2})", re.I
)
_MONTHS = {m: i + 1 for i, m in enumerate("jan feb mar apr may jun jul aug sep oct nov dec".split())}

SKIP_DIRS = {"evidence", ".logreport-work", "reports", "scratch", ".git", "__pycache__"}
TEXT_SUFFIXES = {".log", ".txt", ""}
RISE_FROM_S = 20 * 3600  # day rollover: previous time of day at or after 20:00 ...
RISE_TO_S = 4 * 3600  # ... and the next one at or before 04:00


@dataclass(slots=True)
class Source:
    """A readable log: a plain file or one member of a zip archive."""

    label: str  # path for diagnostics only; never written to a result file
    path: Path
    member: str | None = None
    size: int = 0
    base_epoch: int | None = None  # midnight UTC of the capture day, when the name tells it
    putty_header: bool = False

    def open_lines(self) -> Iterator[bytes]:
        if self.member is None:
            with open(self.path, "rb") as fh:
                yield from fh
            return
        with zipfile.ZipFile(self.path) as zf, zf.open(self.member) as fh:
            yield from io.BufferedReader(fh, 1 << 20)


def _date_from_name(text: str) -> int | None:
    for rx in _NAME_DATE_RES:
        m = rx.search(text)
        if m:
            try:
                return day_epoch(int(m[1]), int(m[2]), int(m[3]))
            except ValueError:
                continue
    m = _NAME_DMY_RE.search(text)
    if m:
        try:
            return day_epoch(int(m[3]), _MONTHS[m[2].lower()], int(m[1]))
        except ValueError:
            return None
    return None


def discover(roots: Iterable[Path]) -> list[Source]:
    """Find log sources below the roots (files or directories)."""
    out: list[Source] = []
    for root in roots:
        if root.is_file():
            files = [root]
        else:
            files = []
            for p in sorted(root.rglob("*")):
                if any(part in SKIP_DIRS for part in p.relative_to(root).parts[:-1]):
                    continue
                if p.is_file():
                    files.append(p)
        for p in files:
            suf = p.suffix.lower()
            if suf == ".zip":
                if "tiles" in p.name.lower():
                    continue
                try:
                    with zipfile.ZipFile(p) as zf:
                        for info in zf.infolist():
                            msuf = Path(info.filename).suffix.lower()
                            if info.is_dir() or msuf not in TEXT_SUFFIXES or info.file_size == 0:
                                continue
                            out.append(
                                Source(
                                    f"{p}!{info.filename}",
                                    p,
                                    info.filename,
                                    info.file_size,
                                    _date_from_name(p.name) or _date_from_name(info.filename),
                                )
                            )
                except (zipfile.BadZipFile, OSError) as exc:
                    print(f"skip zip {p}: {exc}", file=sys.stderr)
            elif suf in TEXT_SUFFIXES and p.name != ".DS_Store":
                try:
                    size = p.stat().st_size
                except OSError:
                    continue
                if size:
                    out.append(Source(str(p), p, None, size, _date_from_name(p.name)))
    return out


@dataclass(slots=True)
class DayTracker:
    """Gives lines that carry only a time of day an increasing timestamp inside one file."""

    base_epoch: int | None
    day: int = 0
    prev_tod: int | None = None

    def stamp(self, tod: int) -> float:
        if self.prev_tod is not None and self.prev_tod >= RISE_FROM_S and tod <= RISE_TO_S:
            self.day += 1
        self.prev_tod = tod
        return (self.base_epoch or 0) + self.day * 86400 + tod

    @property
    def dated(self) -> bool:
        return self.base_epoch is not None


def line_key(raw: bytes) -> int:
    """64-bit hash of a stripped log line."""
    return int.from_bytes(hashlib.blake2b(raw.strip(), digest_size=8).digest(), "little")


@dataclass(slots=True)
class FileResult:
    lines_candidate: int = 0
    lines_duplicate: int = 0
    frames: int = 0
    putty_header: bool = False
    dated: bool = False


@dataclass
class Deduper:
    """Multiset-union deduplication of frame lines across files."""

    seen: dict[int, int] = field(default_factory=dict)

    def begin(self) -> dict[int, int]:
        return {}

    def accept(self, local: dict[int, int], key: int) -> bool:
        n = local.get(key, 0) + 1
        local[key] = n
        return n > self.seen.get(key, 0)

    def commit(self, local: dict[int, int]) -> None:
        seen = self.seen
        for k, n in local.items():
            if n > seen.get(k, 0):
                seen[k] = n


def _priority(src: Source) -> int:
    """Files that can date their lines come first, so a dated copy wins over a dateless one."""
    if src.base_epoch is not None:
        return 0
    try:
        head = b"".join(_first_lines(src, 60))
    except (OSError, zipfile.BadZipFile):
        return 2
    if _PUTTY_RE.search(head):
        return 0
    if re.search(rb"^(?:\d{4}-\d{2}-\d{2}[ T]\d{2}:\d{2}|\[\d{5}\.\d{2}h)", head, re.M):
        return 0
    return 1


def _first_lines(src: Source, n: int) -> list[bytes]:
    out: list[bytes] = []
    for raw in src.open_lines():
        out.append(raw)
        if len(out) >= n:
            break
    return out


def iter_source_frames(
    src: Source,
    dedupe: Deduper,
    result: FileResult,
) -> Iterator[tuple[Frame, float | None, bool]]:
    """Yield (frame, epoch seconds or None, dated) for one source after deduplication."""
    local = dedupe.begin()
    tracker = DayTracker(src.base_epoch)
    result.dated = tracker.dated
    stash: list[tuple[Frame, float | None]] = []
    saw_mh = False

    def stamp(f: Frame) -> float | None:
        if f.abs_ts is not None:
            return f.abs_ts
        if f.tod is not None:
            return tracker.stamp(f.tod)
        return None

    for raw in classic_bytes(src.open_lines()):
        if raw.startswith(b"=~=~") or b"PuTTY log" in raw[:60]:
            m = _PUTTY_RE.search(raw)
            if m and tracker.base_epoch is None:
                try:
                    tracker.base_epoch = day_epoch(int(m[1]), int(m[2]), int(m[3]))
                except ValueError:
                    pass
                else:
                    result.dated = True
                    result.putty_header = True
            continue
        if _CANDIDATE_RE.search(raw) is None:
            continue
        result.lines_candidate += 1
        if not dedupe.accept(local, line_key(raw)):
            result.lines_duplicate += 1
            continue
        f = parse_line(raw.decode("utf-8", "surrogateescape"))
        if f is None:
            continue
        result.frames += 1
        if f.tag == "[LOG]" and f.kind != KIND_RXERR:
            # heard frame in the pre-MH-LoRa capture format
            if f.kind == KIND_ACK:
                yield f, stamp(f), result.dated
            else:
                stash.append((f, stamp(f)))
            continue
        if f.tag == "MH-LoRa":
            saw_mh = True
        if f.kind == KIND_RXERR:
            yield f, stamp(f), result.dated
            continue
        yield f, stamp(f), result.dated
    if not saw_mh:
        for f, ts in stash:
            f.direction = DIR_MH
            yield f, ts, result.dated
    dedupe.commit(local)


def iter_corpus(
    sources: list[Source],
    progress: Callable[[str], None] | None = None,
) -> Iterator[tuple[int, Source, FileResult, Frame, float | None, bool]]:
    """Yield (source index, source, per-file result, frame, ts, dated) over all sources."""
    dedupe = Deduper()
    order = sorted(range(len(sources)), key=lambda i: (_priority(sources[i]), i))
    for i in order:
        src = sources[i]
        res = FileResult()
        if progress:
            progress(f"{src.size / 1e6:8.1f} MB  {src.label}")
        try:
            for f, ts, dated in iter_source_frames(src, dedupe, res):
                yield i, src, res, f, ts, dated
        except (OSError, zipfile.BadZipFile) as exc:
            print(f"read error {src.label}: {exc}", file=sys.stderr)
