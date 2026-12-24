#!/usr/bin/env python3
"""Fail if a tracked settings export carries a credential or its checksum.

A settings export is recognised by its structure, never by its file name:

- JSON with `meshcom_config.settings` (the web export), also when it sits
  inside a larger text such as a saved HTTP response;
- a persist dump: `key=value` lines of the settings store.

Every secret field (backup_nodes.SECRET_KEYS, taken from the firmware's dump
mask) must be empty, "0" or masked, and an export's `crc32` must be masked or
absent: it is computed over the unmasked values.

    python3 tools/settings_dump_lint.py             # all git-tracked files
    python3 tools/settings_dump_lint.py PATH ...    # these files or folders

Output is file and field name only, never a value. Exit 1 on a finding.
"""

from __future__ import annotations

import argparse
import json
import re
import subprocess
import sys
from pathlib import Path
from typing import Any, Iterable, Iterator, List, Optional, Set

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "test" / "golden"))
from backup_nodes import MASK_TOKEN, SECRET_KEYS  # noqa: E402

# "***" is what --dumpsettings itself prints for a set secret.
HARMLESS = ("", "0", 0, MASK_TOKEN, "***")
MASKED_CHECKSUM = MASK_TOKEN

# Generated records with invented values (tools/settings_fixtures.py). Only the
# files the generator lists in INDEX are exempt.
FIXTURES = Path("test/test_settings_migration/fixtures")

# A persist dump line, optionally behind a log prefix ("[..] " or a timestamp).
DUMP_LINE = re.compile(
    r"^(?:\[[^\]\n]*\][ \t]*|\d[\d:.\-T]*[ \t]+)*([a-z][a-z0-9_]*)=([^\r\n]*)", re.M)
# Fewer distinct node_ keys than this is prose or code, not a dump.
DUMP_MIN_KEYS = 3


def exports_in(node: Any) -> Iterator[dict]:
    """Every object below `node` that has meshcom_config.settings."""
    if isinstance(node, dict):
        config = node.get("meshcom_config")
        if isinstance(config, dict) and isinstance(config.get("settings"), dict):
            yield node
        for child in node.values():
            yield from exports_in(child)
    elif isinstance(node, list):
        for child in node:
            yield from exports_in(child)


def json_documents(text: str) -> Iterator[Any]:
    try:
        yield json.loads(text)
        return
    except ValueError:
        pass
    decoder = json.JSONDecoder()
    end = 0
    for match in re.finditer(r'\{\s*"meshcom_config"', text):
        if match.start() < end:
            continue
        try:
            doc, end = decoder.raw_decode(text, match.start())
        except ValueError:
            continue
        yield doc


def findings(text: str) -> List[str]:
    """Names of the fields of one file that must not be there."""
    bad: Set[str] = set()
    if '"meshcom_config"' in text:
        for doc in json_documents(text):
            for export in exports_in(doc):
                config = export["meshcom_config"]
                settings = config["settings"]
                bad.update(k for k in SECRET_KEYS if settings.get(k, "") not in HARMLESS)
                if any(h.get("crc32", MASKED_CHECKSUM) != MASKED_CHECKSUM
                       for h in (export, config, settings)):
                    bad.add("crc32")
    if "node_" in text:
        lines = DUMP_LINE.findall(text)
        if len({k for k, _ in lines if k.startswith("node_")}) >= DUMP_MIN_KEYS:
            for key, value in lines:
                value = value.strip()
                if key in SECRET_KEYS and value not in HARMLESS:
                    bad.add(key)
                if key == "crc32" and value != MASKED_CHECKSUM:
                    bad.add(key)
    return sorted(bad)


def fixture_files(root: Path) -> Set[Path]:
    index = root / FIXTURES / "INDEX"
    if not index.is_file():
        return set()
    return {root / FIXTURES / f"{tag}.rec" for tag in index.read_text().split()}


def tracked_files(root: Path) -> List[Path]:
    out = subprocess.run(["git", "-C", str(root), "ls-files", "-z"],
                         capture_output=True, check=True).stdout
    return [root / name.decode("utf-8", "surrogateescape") for name in out.split(b"\0") if name]


def lint(files: Iterable[Path], exempt: Optional[Set[Path]] = None) -> List[str]:
    """One "file: field" line per finding."""
    problems: List[str] = []
    for path in files:
        if exempt and path in exempt:
            continue
        if not path.is_file():          # deleted but still in the index
            continue
        data = path.read_bytes()
        if b"meshcom_config" not in data and b"node_" not in data:
            continue
        if b"\0" in data:               # firmware images and packet captures
            continue
        text = data.decode("utf-8-sig", errors="replace")
        problems += [f"{path}: {field}" for field in findings(text)]
    return problems


def main(argv: Optional[List[str]] = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("paths", nargs="*", type=Path, help="default: all git-tracked files")
    args = ap.parse_args(argv)
    if args.paths:
        files: List[Path] = []
        for p in args.paths:
            if not p.exists():
                ap.error(f"no such path: {p}")
            files += sorted(f for f in p.rglob("*") if f.is_file()) if p.is_dir() else [p]
        problems = lint(files)
    else:
        problems = lint(tracked_files(ROOT), exempt=fixture_files(ROOT))
    for line in problems:
        print(line)
    print(f"settings_dump_lint: {len(problems)} finding(s)", file=sys.stderr)
    return 1 if problems else 0


if __name__ == "__main__":
    raise SystemExit(main())
