"""TX power limits of the boards: TXP-SX127-01 (at most 17 dBm with an SX127x radio) and TXP-MIN-01 (at least 1 dBm).

RadioLib takes -4..17 and exactly 20 on this chip and refuses 18 and 19. The boot code answers a refused power with a
restart, so a stored 18 or 19 restarted the node forever. Operator decisions 2026-12-23: the limit is 17, and no board offers less than 1 dBm.
"""

from __future__ import annotations

import re
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parents[2]


def _defines(path: Path) -> dict[str, str]:
    text = re.sub(r"//[^\n]*|/\*.*?\*/", "", path.read_text(encoding="utf-8", errors="replace"), flags=re.S)
    return dict(re.findall(r"^[ \t]*#define[ \t]+(\w+)[ \t]+(\S+)", text, flags=re.M))


def _boards() -> list[str]:
    found = []
    for conf in sorted((REPO / "variants").glob("*/configuration.h")):
        text = "\n".join(p.read_text(encoding="utf-8", errors="replace") for p in (conf, conf.with_name("platformio.ini")))
        if re.search(r"^\s*#define\s+SX127X\b|^\s*-D\s*SX127X\b", text, flags=re.M):
            found.append(conf.parent.name)
    return found


def test_all_sx127x_boards_are_found() -> None:
    assert _boards() == ["esp32-loraprs-ra01", "heltec_wifi_lora_32_V2", "ttgo-lora32-v21", "ttgo_tbeam"]


@pytest.mark.parametrize("board", _boards())
def test_every_selectable_power_is_one_the_chip_takes(board: str) -> None:
    fallback = _defines(REPO / "src/configuration_default.h")
    own = _defines(REPO / "variants" / board / "configuration.h")
    low, high, default = (int(own.get(k, fallback[k])) for k in ("TX_POWER_MIN", "TX_POWER_MAX", "TX_OUTPUT_POWER"))
    assert 1 <= low <= default <= high <= 17


def test_no_board_offers_less_than_1_dbm() -> None:
    fallback = _defines(REPO / "src/configuration_default.h")
    low = {
        conf.parent.name: int(_defines(conf).get("TX_POWER_MIN", fallback["TX_POWER_MIN"]))
        for conf in (REPO / "variants").glob("*/configuration.h")
    }
    assert {board: v for board, v in low.items() if v < 1} == {}
