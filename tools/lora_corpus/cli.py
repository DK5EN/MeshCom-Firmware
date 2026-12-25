"""Command line driver: scan logs, print a short report, write the JSON summary."""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

from .corpus import discover, iter_corpus
from .stats import CorpusStats

REPO = Path(__file__).resolve().parent.parent.parent
DEFAULT_OUT = Path(__file__).resolve().parent / "out" / "corpus_summary.json"


def default_roots() -> list[Path]:
    roots = [REPO / "logs", Path.home() / "meshlog"]
    return [r for r in roots if r.exists()]


def run(paths: list[Path], quiet: bool = False) -> CorpusStats:
    sources = discover(paths)
    stats = CorpusStats()
    stats.files_scanned = len(sources)
    stats.zip_members = sum(1 for s in sources if s.member is not None)
    last_result = None
    results = []
    progress = None if quiet else (lambda msg: print(msg, file=sys.stderr, flush=True))
    for idx, _src, res, frame, ts, dated in iter_corpus(sources, progress):
        if res is not last_result:
            results.append(res)
            last_result = res
        stats.add(idx, frame, ts, dated)
    stats.lines_candidate = sum(r.lines_candidate for r in results)
    stats.lines_duplicate = sum(r.lines_duplicate for r in results)
    stats.files_with_frames = sum(1 for r in results if r.frames)
    return stats


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(prog="lora_corpus", description=__doc__)
    ap.add_argument("paths", nargs="*", type=Path, help="log files or folders (default: logs/ and ~/meshlog)")
    ap.add_argument("--out", type=Path, default=DEFAULT_OUT, help="JSON summary path")
    ap.add_argument("--quiet", action="store_true")
    args = ap.parse_args(argv)
    paths = args.paths or default_roots()
    if not paths:
        ap.error("no log folders found")
    stats = run(paths, args.quiet)
    summary = stats.summary()
    summary["meta"]["files_with_frames"] = stats.files_with_frames
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(summary, indent=1, sort_keys=False) + "\n", encoding="utf-8")
    meta = summary["meta"]
    print(
        f"files {meta['files_scanned']} ({meta['files_with_frames']} with frames), "
        f"frame events {meta['frame_events']}, distinct messages {meta['distinct_messages']}, "
        f"span {meta['time_span_first_utc']} .. {meta['time_span_last_utc']}"
    )
    print(f"wrote {args.out}")
    return 0
