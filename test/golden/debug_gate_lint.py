#!/usr/bin/env python3
"""IMAGE-SLIM-01 wave 2: no raw read of --debug / --bledebug / --wxdebug in shared or nRF52 code.

On a normal nRF52 build the code and strings behind bDEBUG, bBLEDEBUG and bWXDEBUG are not in
the image: ``src/debug_gate.h`` turns DBG_GEN / DBG_BLE / DBG_WX into the constant (false) there.
That only works while every READ that guards output uses the macro. A new ``if(bDEBUG)`` in
shared or nRF52 code would silently bring its strings back (one line is cheap, fifty are 20 KB).

This lint scans src/ (not src/esp32 and src/t-deck: ESP32 keeps the variable) and fails on every
use of the three variables that is not

* an assignment (``bDEBUG = ...``: boot restore, command handlers),
* an address-of (``&bDEBUG``: the command table),
* an ``extern`` declaration or the definition in loop_functions.cpp,
* one of the listed state displays in ALLOWED_LINES (info page, ``--info``-style text).

    python3 test/golden/debug_gate_lint.py
    python3 test/golden/debug_gate_lint.py --self-test

Not seen: a read through a stored pointer or of the settings bit itself.

No third-party dependencies: stdlib + type hints only.
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
SRC = REPO_ROOT / "src"
EXCLUDED_DIRS = ("esp32", "t-deck")
NAMES = r"(?:bDEBUG|bBLEDEBUG|bWXDEBUG)"
TOKEN = re.compile(r"\b" + NAMES + r"\b")

CHAR_LIT = re.compile(r"'(?:\\.[0-9a-fA-F]*|[^'\\\n])'")

# A use that is not a read of the switch for output: write, address, declaration/definition.
GENERIC_OK = [
    re.compile(r"(?<![&\w])" + NAMES + r"\s*=(?!=)"),       # assignment
    re.compile(r"(?<=[{,(])\s*&\s*" + NAMES + r"\b"),   # address: command table row or argument, not an operator
    re.compile(r"^\s*extern\s+bool\s+" + NAMES + r"\s*;"),  # declaration
    re.compile(r"^\s*bool\s+" + NAMES + r"\s*=\s*false\s*;"),  # definition
]

# (path relative to src/, regex of the line): reads that show the switch state instead of guarding output.
ALLOWED_LINES = [
    ("web_functions/web_page_info.cpp", re.compile(r'infoOnOff\("Debug(?: WX| BLE)?",\s*' + NAMES + r"\)")),
    ("commands/cmd_replies.cpp", re.compile(r'\(bDEBUG\?"on":"off"\)')),
    # LOG-FORMAT-01: the --setio echo was unconditional; it stays in every build
    ("web_functions/web_setup.cpp", re.compile(r"^\s*if\(bDEBUG\)\s+// not DBG_GEN")),
    ("debug_gate.h", re.compile(r"#define\s+DBG_(?:GEN|BLE|WX)\s+\(" + NAMES + r"\)")),
]


def strip_comments(text: str) -> str:
    """Blank out // and /* */ comments and string literals, keep line numbers."""
    out = []
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        two = text[i:i + 2]
        if two == "//":
            while i < n and text[i] != "\n":
                i += 1
        elif two == "/*":
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append("".join("\n" if ch == "\n" else " " for ch in text[i:j]))
            i = j
        elif c == "'" and (m := CHAR_LIT.match(text, i)):
            out.append("' '")
            i = m.end()
        elif c == '"':
            j = i + 1
            while j < n and text[j] != '"' and text[j] != "\n":
                j += 2 if text[j] == "\\" else 1
            out.append('""')
            i = j + 1 if text[j:j + 1] == '"' else j   # an unterminated literal keeps its newline
        else:
            out.append(c)
            i += 1
    return "".join(out)


def scan_text(rel: str, text: str) -> list[tuple[int, str]]:
    """Return (line, text) of every disallowed use in ``text`` (rel = path below src/)."""
    hits = []
    raw_lines = text.splitlines()
    for no, line in enumerate(strip_comments(text).splitlines(), 1):
        if not TOKEN.search(line):
            continue
        raw = raw_lines[no - 1] if no - 1 < len(raw_lines) else line
        rest = line
        for r in GENERIC_OK:   # take the allowed uses out, then look at what is left of the line
            rest = r.sub(" ", rest)
        if not TOKEN.search(rest):
            continue
        if any(rel == p and r.search(raw) for p, r in ALLOWED_LINES):
            continue
        hits.append((no, raw.strip()))
    return hits


def sources() -> list[Path]:
    out = []
    for p in sorted(SRC.rglob("*")):
        if p.suffix not in (".cpp", ".h", ".c", ".hpp", ".ino"):
            continue
        if p.relative_to(SRC).parts[0] in EXCLUDED_DIRS:
            continue
        out.append(p)
    return out


def run() -> int:
    bad = 0
    for p in sources():
        rel = p.relative_to(SRC).as_posix()
        for no, line in scan_text(rel, p.read_text(errors="replace")):
            print(f"debug_gate_lint: src/{rel}:{no}: raw read of a gated debug switch, use DBG_GEN/DBG_BLE/DBG_WX: {line}")
            bad += 1
    if bad:
        print(f"debug_gate_lint: {bad} raw read(s); see src/debug_gate.h")
        return 1
    print(f"debug_gate_lint: OK ({len(sources())} files)")
    return 0


def self_test() -> int:
    cases = [
        ("a.cpp", "if(bDEBUG) Serial.println(1);", 1),
        ("a.cpp", "else if (bBLEDEBUG && ble)", 1),
        ("a.cpp", "if(Serial && bWXDEBUG)", 1),
        ("a.cpp", "x = bDEBUG ? 1 : 2;", 1),
        ("a.cpp", "if(!bWXDEBUG) return;", 1),
        ("a.cpp", "if(DBG_GEN) Serial.println(1);", 0),
        ("a.cpp", "bDEBUG = meshcom_settings.node_sset & 0x0008;", 0),
        ("a.cpp", "    bWXDEBUG=true;", 0),
        ("a.cpp", '{ "--debug on", &bDEBUG, &x },', 0),
        ("a.cpp", "extern bool bBLEDEBUG;", 0),
        ("a.cpp", "bool bWXDEBUG = false;", 0),
        ("a.cpp", "y = x & bDEBUG;", 1),
        ("a.cpp", "if(c == '\"' && bDEBUG) p();", 1),
        ("a.cpp", "if(bDEBUG) bDEBUG = false;", 1),
        ("a.cpp", "bDEBUG = true; if(bBLEDEBUG) p();", 1),
        ("a.cpp", "toggle(&bDEBUG);", 0),
        ("a.cpp", "// if(bDEBUG) old", 0),
        ("a.cpp", "/* if(bDEBUG) old */ int x;", 0),
        ("a.cpp", 'Serial.println("bDEBUG is on");', 0),
        ("a.cpp", "if(bDEBUG == true) x();", 1),
        ("web_functions/web_page_info.cpp", 'infoOnOff("Debug WX", bWXDEBUG);', 0),
        ("web_functions/web_page_info.cpp", 'if(bWXDEBUG) x();', 1),
        ("a.cpp", 'infoOnOff("Debug WX", bWXDEBUG);', 1),
        ("commands/cmd_replies.cpp", '(bDEBUG?"on":"off"), (bBLEDEBUG?"on":"off")', 0),
        ("commands/cmd_replies.cpp", "if(bBLEDEBUG) x();", 1),
        ("commands/cmd_bench.cpp", '(bDEBUG?"on":"off")', 1),
    ]
    bad = 0
    for rel, text, expected in cases:
        got = len(scan_text(rel, text))
        if got != expected:
            print(f"self-test FAIL: {rel}: {text!r} -> {got} hits, expected {expected}")
            bad += 1
    srcs = {p.relative_to(SRC).as_posix() for p in sources()}
    for must in ("command_functions.cpp", "commands/cmd_replies.cpp", "nrf52/nrf52_main.cpp", "web_functions/web_page_info.cpp"):
        if must not in srcs:
            print(f"self-test FAIL: {must} not in the scanned set")
            bad += 1
    # every macro use in the tree, turned back into the raw variable, must be found
    raw_name = {"DBG_GEN": "bDEBUG", "DBG_BLE": "bBLEDEBUG", "DBG_WX": "bWXDEBUG"}
    for p in sources():
        rel = p.relative_to(SRC).as_posix()
        if rel == "debug_gate.h":
            continue
        code = strip_comments(p.read_text(errors="replace"))
        for no, line in enumerate(code.splitlines(), 1):
            for macro, name in raw_name.items():
                if re.search(rf"\b{macro}\b", line) and not scan_text(rel, re.sub(rf"\b{macro}\b", name, line)):
                    print(f"self-test FAIL: src/{rel}:{no}: {macro} -> {name} would not be found")
                    bad += 1
    if any(s.startswith(("esp32/", "t-deck/")) for s in srcs):
        print("self-test FAIL: an ESP32 or T-Deck file is scanned")
        bad += 1
    if bad:
        return 1
    print("debug_gate_lint self-test: OK")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--self-test", action="store_true", help="check the lint itself")
    args = ap.parse_args()
    return self_test() if args.self_test else run()


if __name__ == "__main__":
    sys.exit(main())
