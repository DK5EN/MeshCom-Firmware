"""Every switch in src/ui_common/ui_form.cpp has its console commands on all three T-Decks.

An unknown command does nothing, so a missing one leaves a dead switch (the T-Deck Pro had no --mute).
"""
import re
from pathlib import Path

SRC = Path(__file__).resolve().parents[2] / "src"
BOARDS = ("BOARD_T_DECK", "BOARD_T_DECK_PLUS", "BOARD_T_DECK_PRO")


def guards(text: str, pos: int) -> list[str]:
    """The #if conditions around a position."""
    stack: list[str] = []
    for line in text[:pos].splitlines():
        m = re.match(r"\s*#\s*(if|ifdef|ifndef|elif|else|endif)\b(.*)", line)
        if not m:
            continue
        word, cond = m.groups()
        if word in ("if", "ifdef", "ifndef"):
            stack.append(f"{word}{cond}")
        elif word == "endif":
            stack.pop()
        else:
            stack[-1] = f"{word}{cond}"
    return stack


def available(name: str) -> bool:
    """A table entry that no board switch keeps from a T-Deck (all have ENABLE_GPS)."""
    for path in (SRC / "commands").glob("*.cpp"):
        text = path.read_text()
        for m in re.finditer(r'\{\s*"(?:--)?' + re.escape(name) + r'"', text):
            if all("ENABLE_GPS" in g or all(re.search(rf"\bdefined\s*\(?\s*{b}\b", g) for b in BOARDS) or g in ("if defined(ESP32)", "if !defined(BOARD_RAK4630)")
                   for g in guards(text, m.start())):
                return True
    return False


def test_every_switch_has_its_commands() -> None:
    form = (SRC / "ui_common/ui_form.cpp").read_text()
    names = re.findall(r'"(\w+)"', re.search(r"names\[\] = \{([^}]*)\}", form).group(1))
    assert len(names) == 7
    missing = [f"{n} {s}" for n in names for s in ("on", "off") if not available(f"{n} {s}")]
    assert missing == []
