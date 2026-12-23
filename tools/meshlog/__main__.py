"""`python3 -m tools.meshlog convert OLD NEW`, `... stats FILE` and `... classic [FILE...]`."""

from __future__ import annotations

import argparse
import io
import re
import sys
from collections import Counter

from .classic import classic_lines
from .reader import Line, open_log, read_log
from .writer import convert

_SHAPE_SUBS = (
    (re.compile(r"\b[A-Z]{1,2}\d[A-Z]{1,4}(?:-\d{1,2})?\b"), "CALL"),
    (re.compile(r"\b[0-9A-F]{8}\b"), "HEX"),
    (re.compile(r"\d+"), "N"),
)


def shape(line: Line) -> str:
    """An unrecognised line with its numbers and call signs blanked, for counting."""
    body = line.raw[len(line.prefix) :].strip()[:200]
    for regex, repl in _SHAPE_SUBS:
        body = regex.sub(repl, body)
    return body[:80]


def stats(path: str, top: int) -> None:
    formats: Counter[str] = Counter()
    events: Counter[str] = Counter()
    unknown: Counter[str] = Counter()
    broken = lost = reboots = 0
    for line in read_log(path):
        formats[line.format] += 1
        broken += line.broken
        lost += line.gap
        reboots += line.reboot
        if line.event:
            events[line.event] += 1
        elif line.format == "old":
            unknown[shape(line)] += 1
    print(f"lines {sum(formats.values())}: " + ", ".join(f"{k} {v}" for k, v in formats.items()))
    print(f"broken {broken}, lost by number {lost}, reboots {reboots}")
    print(f"\nevents ({sum(events.values())} lines):")
    for name, n in events.most_common():
        print(f"  {n:9d}  {name}")
    print(f"\nunrecognised old lines ({sum(unknown.values())}), most frequent shapes:")
    for text, n in unknown.most_common(top):
        print(f"  {n:9d}  {text!r}")


def classic(paths: list[str]) -> None:
    """Old lines to stdout, byte for byte where the input was already old."""
    dropped: Counter[str] = Counter()
    out = sys.stdout.buffer
    for path in paths or ["-"]:
        if path == "-":
            source = io.TextIOWrapper(
                sys.stdin.buffer, encoding="utf-8", errors="surrogateescape", newline="\n"
            )
        else:
            source = open_log(path)
        try:
            for text in classic_lines(source, dropped):
                out.write(text.encode("utf-8", "surrogateescape"))
        finally:
            if path != "-":
                source.close()
    out.flush()
    if dropped:
        most = ", ".join(f"{k} {v}" for k, v in dropped.most_common(5))
        print(f"meshlog: {dropped.total()} events without an old line ({most})", file=sys.stderr)


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(prog="python3 -m tools.meshlog", description=__doc__)
    sub = ap.add_subparsers(dest="cmd", required=True)
    conv = sub.add_parser("convert", help="rewrite an old recording into the new format")
    conv.add_argument("old")
    conv.add_argument("new")
    st = sub.add_parser("stats", help="count formats, events and unrecognised shapes")
    st.add_argument("file")
    st.add_argument("--top", type=int, default=20)
    cl = sub.add_parser("classic", help="translate new lines back into old lines, to stdout")
    cl.add_argument("files", nargs="*", help="plain or .gz; stdin without one")
    args = ap.parse_args(argv)
    try:
        if args.cmd == "classic":
            classic(args.files)
        elif args.cmd == "convert":
            print(f"{convert(args.old, args.new)} lines written")
        else:
            stats(args.file, args.top)
    except BrokenPipeError:
        return 1
    except (OSError, ValueError, EOFError) as exc:
        print(f"meshlog: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
