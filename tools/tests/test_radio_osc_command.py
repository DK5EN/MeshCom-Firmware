"""EORA-TX-01: --radioosc exists on the EoRa-S3-400TB only, and only the four mode words switch the radio.

No native env compiles the command files and no bench board is an EoRa, so this reads the sources.
"""

import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
COMMANDS = ROOT / "src" / "commands"
GUARD = "#if defined(BOARD_EORA_S3_400TB)"


def _text(name: str) -> str:
    return (COMMANDS / name).read_text(encoding="utf-8")


def _split(text: str) -> tuple[str, str]:
    """(lines inside a `#if defined(BOARD_EORA_S3_400TB)` block, all other lines)."""
    inside: list[str] = []
    outside: list[str] = []
    stack: list[bool] = []
    for line in text.splitlines():
        directive = line.strip()
        if directive.startswith("#if"):
            stack.append(directive == GUARD)
        elif directive.startswith(("#else", "#elif")):
            stack[-1] = False
        elif directive.startswith("#endif"):
            stack.pop()
        else:
            (inside if any(stack) else outside).append(line)
    return "\n".join(inside), "\n".join(outside)


def _handler() -> str:
    match = re.search(r"^static CmdEnd cmdRadioOsc\(.*?^}", _text("cmd_radio.cpp"), re.S | re.M)
    assert match, "cmdRadioOsc() is gone"
    return match[0]


def test_row_handler_help_and_info_are_inside_the_board_guard() -> None:
    for name, needle in (
        ("cmd_radio.cpp", '{"radioosc", cmdRadioOsc}'),
        ("cmd_radio.cpp", "static CmdEnd cmdRadioOsc("),
        ("cmd_help.cpp", "--radioosc xtal/tcxo/tcxo22/auto"),
        ("cmd_replies.cpp", "...LoRa osc: %s"),
    ):
        inside, outside = _split(_text(name))
        assert needle in inside, f"{name}: {needle} missing"
        assert "radioosc" not in outside.lower() and "radioOsc" not in outside, f"{name}: outside the guard"


def test_each_word_maps_to_its_request() -> None:
    pairs = re.findall(r'\{"(\w+)", (ROSC_REQ_\w+)\}', _handler())
    assert pairs == [
        ("xtal", "ROSC_REQ_XTAL"),
        ("tcxo", "ROSC_REQ_TCXO"),
        ("tcxo22", "ROSC_REQ_TCXO22"),
        ("auto", "ROSC_REQ_AUTO"),
    ]


def test_bare_command_reports_and_unknown_word_is_refused_before_any_switch() -> None:
    body = _handler()
    bare = body[body.index("if(*arg == '\\0')") : body.index("    else\n")]
    assert "radioOscReport()" in bare
    assert "radioOscSet" not in bare
    assert body.count("radioOscSet(") == 1
    refusal = body.index("use xtal, tcxo, tcxo22 or auto")
    assert refusal < body.index("return CMD_DONE;", refusal) < body.index("radioOscSet(")
