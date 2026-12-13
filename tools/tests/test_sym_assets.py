"""SYMPICK assets (operator 2026-12-13): the APRS symbol picker costs at most 10 KB of flash on every board.

The sprite aprs-sym-top.png holds the 32 most-used symbols of the MeshMap census (tools/aprs-symbols/top-symbols.txt),
the names of all symbols ride in mc.js (mcsym.js). tools/build_sym_assets.py builds both plus web_sym_top.h.
"""

import gzip
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
WEB = ROOT / "src" / "web_functions" / "web"
BUDGET = 10 * 1024


def _block(text: str, name: str) -> str:
    a = text.index(f"// {name}-JS-BEGIN")
    return text[a : text.index(f"// {name}-JS-END", a)]


def test_generated_files_match_their_inputs() -> None:
    r = subprocess.run([sys.executable, str(ROOT / "tools" / "build_sym_assets.py"), "--check"], capture_output=True, text=True)
    assert r.returncode == 0, r.stdout + r.stderr


def test_sprite_is_8_by_4_tiles_of_24_px() -> None:
    png = (WEB / "aprs-sym-top.png").read_bytes()
    assert png[:8] == b"\x89PNG\r\n\x1a\n"
    w, h = struct.unpack(">II", png[16:24])
    assert (w, h) == (192, 96)


def test_top_list_is_ordered_by_use_and_header_agrees() -> None:
    rows = [l.split() for l in (ROOT / "tools" / "aprs-symbols" / "top-symbols.txt").read_text().splitlines() if l and not l.startswith("#")]
    counts = [int(c) for _, c in rows]
    assert len(rows) == 32 and counts == sorted(counts, reverse=True)
    h = (ROOT / "src" / "web_functions" / "web_sym_top.h").read_text()
    assert '#define WEB_SYM_TOP "' + "".join(p for p, _ in rows).replace("\\", "\\\\") + '"' in h


def test_picker_flash_cost_stays_within_budget() -> None:
    png = (WEB / "aprs-sym-top.png").stat().st_size
    names = len(gzip.compress((WEB / "mcsym.js").read_bytes(), 9))
    js = len(gzip.compress(_block((WEB / "mc.js").read_text(), "SYMPICK").encode(), 9))
    css = len(gzip.compress("\n".join(l for l in (WEB / "mc.css").read_text().splitlines() if ".sym" in l or "#symbtn" in l).encode(), 9))
    total = png + names + js + css
    assert total <= BUDGET, f"picker {total} B (png {png}, names {names}, js {js}, css {css}) over {BUDGET} B"


def test_full_sheets_are_tool_inputs_not_firmware() -> None:
    assert not (WEB / "aprs-sym-0.png").exists() and not (WEB / "aprs-sym-1.png").exists()
    assets = (ROOT / "src" / "web_functions" / "web_assets.h").read_text()
    assert "web_aprs_sym_top_png" in assets and "web_aprs_sym_0_png" not in assets
