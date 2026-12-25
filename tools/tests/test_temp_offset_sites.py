"""TEMP-OFF-01: every driver that stores a temperature adds the configured offset at the read site.

AHT20 and SHT21 (45d6ef14), then DHT11/22 and the RAK's LPS22 (upstream #1418) stored the raw reading, so
--tempoff was accepted and did nothing. The scan finds a new driver that repeats this."""

from __future__ import annotations

import re
from pathlib import Path

SRC = Path(__file__).resolve().parents[2] / "src"

# an assignment whose right side reads a sensor: x.temperature, x.getTemperature(), the DS18B20's TemperatureSum
READ = re.compile(r"^[^\n=/]*[^=!<>\n]=(?!=)[^;\n=]*(?:\.temperature\b|\.getTemperature\(\)|\bTemperatureSum\b)[^;\n]*;", re.M)
OFFSET = re.compile(r"\+\s*meshcom_settings\.node_temp[io]_off\b")
# the read-ok flags (node_temp_ok = ... isfinite(x.temperature)) are not temperature stores
OK_FLAG = re.compile(r"\s*node_temp2?_ok\s*=")
# P-0547: the range check looks at the raw reading on purpose; it yields a flag, not a temperature
RANGE_FLAG = re.compile(r"\s*const bool \w+ = sens(?:Temp|Press)Plausible\([^;]*\);\Z")


def _sites() -> dict[str, list[str]]:
    out: dict[str, list[str]] = {}
    for p in sorted(SRC.rglob("*.cpp")):
        hits = [m.group(0).strip() for m in READ.finditer(p.read_text(errors="replace"))
                if not OK_FLAG.match(m.group(0)) and not RANGE_FLAG.match(m.group(0))]
        if hits:
            out[str(p.relative_to(SRC))] = hits
    return out


def test_every_temperature_read_site_adds_the_offset() -> None:
    raw = [f"{f}: {line}" for f, lines in _sites().items() for line in lines if not OFFSET.search(line)]
    assert not raw, raw


def test_scan_still_sees_every_driver() -> None:
    """Guards the scan itself: a renamed variable must not turn the test above into a no-op."""
    n = {f: len(lines) for f, lines in _sites().items()}
    assert n == {
        "aht20.cpp": 1,
        "bme680.cpp": 1,
        "bmp390.cpp": 1,
        "bmx280.cpp": 1,
        "nrf52/nrf52_main.cpp": 2,   # SHTC3, LPS22
        "onewire_functions.cpp": 2,  # DHT, DS18B20
        "sht21.cpp": 1,
    }, n


def test_lps22_takes_the_main_offset() -> None:
    t = (SRC / "nrf52" / "nrf52_main.cpp").read_text(errors="replace")
    i = t.index("void getPRESSURE(void)\n{")
    body = t[i:t.index("\n}\n", i)]
    assert "const float lps_temp = temp.temperature + meshcom_settings.node_tempi_off;" in body
    assert "meshcom_settings.node_temp = lps_temp;" in body
    # the QNH reduction has to use the corrected value: it comes after the assignment
    assert body.index("node_tempi_off") < body.index("qnhFromQfe(")
