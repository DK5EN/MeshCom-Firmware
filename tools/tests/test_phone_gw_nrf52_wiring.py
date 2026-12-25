"""The phone gateway is for nRF52 boards without Ethernet: its wiring must not sit inside the Ethernet blocks."""

import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def _guards_at(path: str, needle: str) -> list[list[str]]:
    """The open preprocessor conditions at every line that holds the needle."""
    stack: list[str] = []
    found: list[list[str]] = []
    for line in (ROOT / path).read_text(encoding="utf-8", errors="replace").splitlines():
        text = line.strip()
        if re.match(r"#\s*if", text):
            stack.append(text)
        elif re.match(r"#\s*(else|elif)", text):
            stack[-1] = f"{text} of {stack[-1]}"
        elif re.match(r"#\s*endif", text):
            stack.pop()
        elif needle in text and not text.startswith("//"):
            found.append(list(stack))
    return found


def test_loop_call_is_outside_the_ethernet_block() -> None:
    calls = _guards_at("src/nrf52/nrf52_main.cpp", "phoneGwLoop();")
    assert len(calls) == 1
    assert not [g for g in calls[0] if "ETH" in g], calls[0]


def test_queue_stops_without_the_phone_where_no_own_way_exists() -> None:
    guards = _guards_at("src/udp_functions.cpp", "if(!gwHasWay())")
    assert any(any("!PGW_HAS_OWN_WAY" in g for g in open_) for open_ in guards), guards


def test_telemetry_goes_over_lora_while_the_phone_is_away() -> None:
    code = (ROOT / "src/loop_functions.cpp").read_text(encoding="utf-8", errors="replace")
    assert "const bool bToServer = gwLinkServerAlive(bGATEWAY, meshcom_settings.node_hasIPaddress, millis());" in code
    assert "if(bViaAprs && !bToServer)" in code
