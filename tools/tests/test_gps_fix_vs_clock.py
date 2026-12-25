"""#1451: code that takes the GPS as a clock asks gpsFixHasTime(), never the bare position fix."""

import re
from pathlib import Path

SRC = Path(__file__).resolve().parents[2] / "src"

# file -> number of places where the fix decides about the clock
CLOCK_SITES = {
    "aprs_is_client.cpp": 1,
    "cet_age.h": 1,
    "esp32/esp32_main.cpp": 2,
    "loop_functions.cpp": 1,
    "lora_functions.cpp": 2,
    "mc5_app_glue.cpp": 2,
    "nrf52/nrf52_main.cpp": 3,
    "rm_runtime.cpp": 1,
}
CLOCK_WORDS = re.compile(r"bNTPDateTimeValid|rtcTimeValid|timeClient|TR_GPS|cetRestampAllowed|clkIn\.|cetGpsLive|RTC")


def code_lines(path: Path) -> list[str]:
    return [line.split("//")[0] for line in path.read_text(errors="replace").splitlines()]


def test_clock_sites_ask_for_a_fix_with_time() -> None:
    for name, count in CLOCK_SITES.items():
        found = sum(line.count("gpsFixHasTime()") for line in code_lines(SRC / name))
        assert found == count, name


def test_no_clock_decision_on_the_bare_fix() -> None:
    hits = [
        f"{path.relative_to(SRC)}: {line.strip()}"
        for path in SRC.rglob("*")
        if path.suffix in {".cpp", ".h"}
        for line in code_lines(path)
        if re.search(r"\bposinfo_fix\b", line) and CLOCK_WORDS.search(line)
    ]
    assert not hits


def test_every_fix_says_whether_its_date_is_usable() -> None:
    for path in SRC.rglob("*.cpp"):
        lines = code_lines(path)
        for i, line in enumerate(lines):
            if re.search(r"\bposinfo_fix = true;", line):
                assert "posinfo_date_ok = " in lines[i + 1], f"{path.name}:{i + 1}"
