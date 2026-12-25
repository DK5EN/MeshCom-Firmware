"""4 MB ESP32 images link sscanf() as siscanf(), which knows no float formats (tools/mc_build_defines.py).
So no firmware source may read a float with sscanf(): scanNum() in src/scan_num.h does that."""

import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CALL = re.compile(r'scanf\s*\([^;]*?"([^"]*)"')
FLOAT = re.compile(r"%\*?\d*(?:l|L)?[aefgAEFG]")


def float_scans(text: str) -> list[str]:
    code = re.sub(r"//[^\n]*|/\*.*?\*/", "", text, flags=re.S)
    return [m[1] for m in CALL.finditer(code) if FLOAT.search(m[1])]


def test_the_search_finds_a_float_format() -> None:
    assert float_scans('if(sscanf(t, "%15s %lf", a, &b) == 2)') == ["%15s %lf"]
    assert float_scans('sscanf(t, "%d %7s%n", &a, b, &n);') == []


def test_no_source_scans_a_float() -> None:
    bad = {}
    for p in sorted((ROOT / "src").rglob("*")):
        if p.suffix in {".cpp", ".h", ".c", ".hpp"} and (found := float_scans(p.read_text(errors="replace"))):
            bad[str(p.relative_to(ROOT))] = found
    assert bad == {}


def test_no_source_prints_a_float_to_a_stream() -> None:
    """printf(), fprintf() and vprintf() print no floats on the 4 MB ESP32 boards; Serial.printf() and snprintf() do."""
    call = re.compile(r'(?<![\w.>:])f?printf\s*\((?:\s*std(?:out|err)\s*,)?\s*"([^"]*)"')
    bad = {}
    for p in sorted((ROOT / "src").rglob("*.cpp")):
        if "t5-epaper" in p.parts:  # keeps the full printf()
            continue
        code = re.sub(r"//[^\n]*|/\*.*?\*/", "", p.read_text(errors="replace"), flags=re.S)
        if found := [m[1] for m in call.finditer(code) if re.search(r"%[-+ #0]*\d*(?:\.\d+)?l?[aefgAEFG]", m[1])]:
            bad[str(p.relative_to(ROOT))] = found
    assert bad == {}
