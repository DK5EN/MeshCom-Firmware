"""TX power limits of the boards: TXP-SX127-02 (SX127x radio: 2..17 and 20 dBm) and TXP-MIN-01 (at least 1 dBm).

On the amplifier output of this chip RadioLib takes 2..17 and exactly 20 (high power mode) and refuses 18 and 19. The boot
code answers a refused power with a restart, so a stored 18 or 19 restarted the node forever. Below 2 dBm RadioLib uses the
other output, which has no antenna on these modules. The firmware knows an SX127x board by its limit of 20 dBm
(txPowerAllowed()), so no other board may use that limit. Operator decisions 2026-12-23 and 2026-12-25.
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
    assert low == 2
    assert high == 20 or high <= 17
    assert default in range(low, min(high, 17) + 1) or default == high == 20


def test_only_sx127x_boards_have_the_limit_20() -> None:
    fallback = _defines(REPO / "src/configuration_default.h")
    boards = [
        conf.parent.name
        for conf in sorted((REPO / "variants").glob("*/configuration.h"))
        if int(_defines(conf).get("TX_POWER_MAX", fallback["TX_POWER_MAX"])) == 20
    ]
    assert boards == ["esp32-loraprs-ra01", "ttgo-lora32-v21", "ttgo_tbeam"]


def test_radiolib_refuses_exactly_what_the_firmware_refuses() -> None:
    """The rule is a copy of SX1278::checkOutputPower(); a RadioLib update that changes it must show up here."""
    lib = sorted((REPO / ".pio/libdeps").glob("*/RadioLib/src/modules/SX127x/SX1278.cpp"))
    lib = [p for p in lib if p.parts[-6] == "ttgo_tbeam"]
    if not lib:
        pytest.skip("ttgo_tbeam has not been built here")
    text = lib[0].read_text(encoding="utf-8", errors="replace")
    assert "bool useRfo = (power < 2) || forceRfo;" in text
    assert "RADIOLIB_CHECK_RANGE(power, 2, 17, RADIOLIB_ERR_INVALID_OUTPUT_POWER);" in text
    assert "if(power != 20) {" in text


def test_no_board_offers_less_than_1_dbm() -> None:
    fallback = _defines(REPO / "src/configuration_default.h")
    low = {
        conf.parent.name: int(_defines(conf).get("TX_POWER_MIN", fallback["TX_POWER_MIN"]))
        for conf in (REPO / "variants").glob("*/configuration.h")
    }
    assert {board: v for board, v in low.items() if v < 1} == {}
