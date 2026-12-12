"""Structural pin for the INA226 block of the web UI info page (src/web_functions/web_page_info.cpp).

The vBUS label carried a stray '<' ("vBUS<: 12.21V"), which the browser shows literally or starts
parsing as a tag. Units must match the firmware values: node_vbus V, node_vshunt mV,
node_vcurrent mA, node_vpower mW (P-0391).

INA_WEB_SRC_ROOT points the test at a mutated copy of src/ (mutation proof).
"""

import os
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SRC = Path(os.environ.get("INA_WEB_SRC_ROOT", ROOT / "src"))


def _block() -> str:
    """The INA226 line: one infoOnOff row (switch and values together, WEB-UI-02 wave 2)."""
    t = (SRC / "web_functions" / "web_page_info.cpp").read_text(errors="replace")
    i = t.index("#if defined (ENABLE_INA226)")
    j = t.index('infoOnOff("INA226",', i)
    return t[i:j]


def _formats(block: str) -> list[str]:
    return re.findall(r'snprintf\(ina, sizeof\(ina\), "([^"]*)"', block)


def test_no_stray_angle_bracket_in_labels() -> None:
    fmts = _formats(_block())
    assert fmts, "INA226 value format not found"
    for fmt in fmts:
        assert "<" not in fmt, f"stray '<' in INA226 label: {fmt!r}"


def test_units_match_firmware_values() -> None:
    fmts = _formats(_block())
    assert fmts == ["vBUS %.2fV, vSHUNT %.2fmV, vCURRENT %.1fmA, vPOWER %.1fmW"]


def test_row_carries_switch_and_values() -> None:
    t = (SRC / "web_functions" / "web_page_info.cpp").read_text(errors="replace")
    assert 'infoOnOff("INA226", bINA226ON, bINA226ON ? ina : NULL);' in t
    assert 'node_vbus, meshcom_settings.node_vshunt, meshcom_settings.node_vcurrent, meshcom_settings.node_vpower' in t
