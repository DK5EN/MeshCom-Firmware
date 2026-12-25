"""P-0469 / ETH-ELITE-01: no board may use a LoRa control line for Ethernet reset, chip select or interrupt."""

import re
from pathlib import Path

DUMP = Path(__file__).resolve().parents[2] / "test/golden/native/variant-macros-effective.txt"
ETH = ("ETH_RST_PIN", "ETH_CS_PIN", "ETH_INT_PIN")
LORA = re.compile(r"(RADIO|LORA)_\w*(BUSY|CS|NSS|IRQ|DIO\d|RST|RESET)\w*$")


def pins() -> dict[str, dict[str, int]]:
    out: dict[str, dict[str, int]] = {}
    for line in DUMP.read_text().splitlines():
        m = re.match(r"(\S+) (\w+)=\(?(-?\d+)\)?$", line)
        if m:
            out.setdefault(m[1], {})[m[2]] = int(m[3])
    return out


def test_ethernet_control_pins_are_not_lora_pins() -> None:
    boards = {env: p for env, p in pins().items() if any(k in p for k in ETH)}
    assert {"T-ETH-ELITE_1262", "LilyGo_T_Connect_Pro"} <= set(boards)
    clashes = []
    for env, p in boards.items():
        lora = {k: v for k, v in p.items() if LORA.fullmatch(k) and v >= 0}
        assert lora, f"{env}: no LoRa pins found"
        clashes += [f"{env}: {e}={p[e]} is also {k}" for e in ETH if p.get(e, -1) >= 0 for k, v in lora.items() if v == p[e]]
    assert not clashes
