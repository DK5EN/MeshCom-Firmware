"""The setup page lays its elements out in CSS grids: `grid3` rows are label + input + button
(`_create_setup_textinput_element`, `_create_setup_numberinput_element`), `grid2` rows are
label + switch (`_create_setup_switch_element`). An element in the wrong grid shifts every
later cell (2026-12-11: the beeper switches inside the grid3 block put the buttons left and
the inputs right in "External Hardware Settings")."""

import os
import re
from pathlib import Path

ROOT = Path(os.environ.get("MC_TEST_ROOT", Path(__file__).resolve().parents[2]))
SRC = ROOT / "src" / "web_functions" / "web_page_setup.cpp"  # WEB-UI-02: sub_page_setup() moved here

CELLS = {
    "_create_setup_textinput_element": 3,
    "_create_setup_numberinput_element": 3,
    "_create_setup_switch_element": 2,
}
CALL = re.compile(r"^\s*(" + "|".join(CELLS) + r")\(\s*\"([^\"]*)\"")
GRID = re.compile(r'class=\\"grid grid([23])\\"')


def misplaced() -> list[str]:
    bad: list[str] = []
    grid: int | None = None
    for n, line in enumerate(SRC.read_text(encoding="utf-8").splitlines(), 1):
        if "web_client.print" in line:
            m = GRID.search(line)
            if m:
                grid = int(m.group(1))
            elif "</div>" in line:
                grid = None
        c = CALL.match(line)
        if c and grid is not None and CELLS[c.group(1)] != grid:
            bad.append(f"web_page_setup.cpp:{n} {c.group(2)} ({CELLS[c.group(1)]} cells) in grid{grid}")
    return bad


def test_every_setup_element_sits_in_a_grid_with_its_cell_count() -> None:
    assert misplaced() == []
