"""The setup page explains the TX power of amplified LoRa modules on every E22 board and on no other."""

import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DEFINE = re.compile(r"^#define LORA_MODULE_PA_HINT\b", re.M)


def test_every_e22_board_and_no_other_sets_the_hint() -> None:
    configs = {p.parent.name: p.read_text(errors="replace") for p in ROOT.glob("variants/*/configuration.h")}
    e22 = {name for name, text in configs.items() if re.search(r"^#define MODUL_HARDWARE \w*_E22\b", text, re.M)}
    assert len(e22) == 6
    assert {name for name, text in configs.items() if DEFINE.search(text)} == e22


def test_hint_stands_at_the_tx_power_and_only_there() -> None:
    page = (ROOT / "src/web_functions/web_page_setup.cpp").read_text()
    blocks = re.findall(r"#if defined\(LORA_MODULE_PA_HINT\)\n(.*?)#endif", page, re.S)
    assert len(blocks) == 1
    assert "E22-900M33S: set 9 dBm" in blocks[0]
    assert page.index('"LoRa TX power"') < page.index(blocks[0]) < page.index('id=\\"maxhop\\"')
