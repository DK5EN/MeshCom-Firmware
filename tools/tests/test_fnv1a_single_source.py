"""HASH-DRY-01: the FNV-1a prime and start value are written in src/fnv1a.h only."""

from __future__ import annotations

import re
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / "src"
HOME = Path("src") / "fnv1a.h"

PRIME = 16777619  # 0x01000193
START = 2166136261  # 0x811C9DC5

_NOT_WORD = r"(?<![0-9A-Za-z_])"
_NOT_WORD_AFTER = r"(?![0-9A-Za-z_])"
_SUFFIX = r"[uUlL]*"


def _pattern(value: int) -> re.Pattern[str]:
    dec = rf"0*{value}"
    hexa = rf"0[xX]0*{value:x}"
    return re.compile(_NOT_WORD + rf"(?:{hexa}|{dec})" + _SUFFIX + _NOT_WORD_AFTER, re.IGNORECASE)


_PATTERNS = (_pattern(PRIME), _pattern(START))
_DIGIT_SEP = re.compile(r"(?<=[0-9A-Fa-f])'(?=[0-9A-Fa-f])")


def find_constants(text: str) -> list[str]:
    """Every spelling of the prime or the start value in text (C++14 digit separators ignored)."""
    text = _DIGIT_SEP.sub("", text)
    return [m.group(0) for p in _PATTERNS for m in p.finditer(text)]


def test_matcher_catches_every_spelling() -> None:
    planted = [
        "h = (h ^ c) * 16777619u;",
        "h *= 16777619UL;",
        "h *= 0x01000193;",
        "h *= 0x1000193ul;",
        "h *= 0X01000193U;",
        "uint32_t h = 2166136261;",
        "uint32_t h = 0x811C9DC5;",
        "uint32_t h = 0x811c9dc5u;",
        "uint32_t h = 0x0811c9dc5LU;",
        "uint32_t h = 002166136261ull;",
        "h = 16'777'619;",
        "(2166136261UL)",
    ]
    for snippet in planted:
        assert find_constants(snippet), snippet


def test_matcher_ignores_other_numbers() -> None:
    clean = [
        "h * 31 + c",
        "x = 116777619;",
        "x = 166777619u;",
        "x = 21661362610;",
        "x = 0x1000193F;",
        "x = 0x11000193;",
        "x = 0x811C9DC50;",
        "name_16777619",
        "0x811C9DC4",
    ]
    for snippet in clean:
        assert not find_constants(snippet), snippet


def test_constants_only_in_fnv1a_header() -> None:
    assert find_constants((ROOT / HOME).read_text()), "src/fnv1a.h must hold the constants"
    offenders: list[str] = []
    for path in sorted(SRC.rglob("*")):
        rel = path.relative_to(ROOT)
        if not path.is_file() or rel == HOME:
            continue
        try:
            text = path.read_text(errors="strict")
        except UnicodeDecodeError:
            continue
        for lineno, line in enumerate(text.splitlines(), 1):
            if find_constants(line):
                offenders.append(f"{rel}:{lineno}")
    assert not offenders, "FNV-1a constant outside src/fnv1a.h (use fnv1aAdd/fnv1aStr/fnv1aBuf): " + ", ".join(offenders)
