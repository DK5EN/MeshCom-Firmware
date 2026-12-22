#!/usr/bin/env python3
"""The one reader of the console command names in the firmware source (CMD-TABLE-01).

Three places define a command: the if/else chain in src/command_functions.cpp, the on/off rows of COMMAND_TOGGLES and
the rows of the command table in src/commands/. Lints and generators ask here, so none of them goes blind when a command
moves from one place to another.
"""

from __future__ import annotations

import re
from dataclasses import dataclass
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CHAIN_FILE = ROOT / "src" / "command_functions.cpp"
TABLE_DIR = ROOT / "src" / "commands"

_CHAIN = re.compile(
    r'command(?:Check|Matches|MatchesBare)\(\s*msg_text\s*\+\s*\d+\s*,\s*(?:\(\s*char\s*\*\s*\)\s*)?"((?:[^"\\]|\\.)*)"'
)
_TOGGLE = re.compile(r'^\s*\{\s*"--((?:[^"\\]|\\.)*)"')
_ROW = re.compile(r'^\s*\{\s*"((?:[^"\\]|\\.)*)"\s*,\s*CMD_(WORD|ARG|BARE)\b')


@dataclass(frozen=True)
class Command:
    name: str  # without the leading "--"; an argument command ends in a space
    kind: str  # "chain", "toggle" or "table"
    file: Path
    line: int


def _strip_comment(line: str) -> str:
    return "" if line.lstrip().startswith(("//", "*", "/*")) else line


def commands() -> list[Command]:
    out: list[Command] = []
    for i, raw in enumerate(CHAIN_FILE.read_text().split("\n"), 1):
        line = _strip_comment(raw)
        if m := _TOGGLE.match(line):
            out.append(Command(m.group(1), "toggle", CHAIN_FILE, i))
        out += [Command(m.group(1), "chain", CHAIN_FILE, i) for m in _CHAIN.finditer(line)]
    for f in sorted(TABLE_DIR.glob("*.cpp")) if TABLE_DIR.is_dir() else []:
        for i, raw in enumerate(f.read_text().split("\n"), 1):
            if m := _ROW.match(_strip_comment(raw)):
                out.append(Command(m.group(1), "table", f, i))
    return out


def names() -> list[str]:
    """Every command name once, sorted: the result does not depend on where a command lives."""
    return sorted({c.name for c in commands()})


if __name__ == "__main__":
    for c in commands():
        print(f"{c.kind:6} {c.file.relative_to(ROOT)}:{c.line} {c.name}")
