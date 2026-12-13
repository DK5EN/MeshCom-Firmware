"""A refused command argument reaches the phone. 2026-12-12: "--wifitxpower 25" from the app was refused with a
printfdeb() line only (serial and net console); the phone saw nothing and could not tell refused from accepted.
CMD-REFUSE-01: every range or not-a-number refusal in commandAction() goes through cmdRefuse(), which also sends
the text as a "response" frame when the command came over the phone link."""

import os
import re
from pathlib import Path

ROOT = Path(os.environ.get("MC_TEST_ROOT", Path(__file__).resolve().parents[2]))
SRC = "src/command_functions.cpp"

# Refusals that already answer the phone with the command echo (cmdPosRange, --setalt): left as they are.
ECHOING = ("%s out of range (%s), ignored", "alt out of range (-1000..40000 m, -1 = not set), ignored")
REFUSAL = re.compile(r'printfdeb\("[^"]*(?:not between|out of range|is not a number|must be 11 or 22)')


def _src() -> str:
    return (ROOT / SRC).read_text(encoding="utf-8")


def test_no_range_refusal_goes_to_serial_only() -> None:
    left = [
        line.strip()
        for line in _src().splitlines()
        if REFUSAL.search(line) and not any(e in line for e in ECHOING)
    ]
    assert left == [], f"refusals that never reach the phone: {left}"


def test_wifitxpower_refusal_uses_the_helper() -> None:
    src = _src()
    block = src[src.index('(char*)"wifitxpower ") == 0)') :][:700]
    assert re.search(r'cmdRefuse\("wifitxpower %i not between', block)
    assert 'cmdArgNotNumber("wifitxpower"' in block


def test_not_a_number_goes_through_the_helper() -> None:
    src = _src()
    body = src[src.index("static void cmdArgNotNumber(") :][:200]
    assert 'cmdRefuse("%s: <%s> is not a number' in body


def test_helper_answers_the_phone_only_for_phone_commands() -> None:
    src = _src()
    phone = src[src.index("static void cmdRefusePhone(char *text)") :][:500]
    assert re.search(r"if\(!s_cmdFromPhone\)\s*return;", phone)
    assert "addBLECommandBack(text);" in phone
    helper = src[src.index("static void cmdRefuse(const char *fmt, ...)\n{") :][:400]
    assert 'printfdeb("%s", buf);' in helper and "cmdRefusePhone(buf);" in helper


def test_command_action_scopes_the_phone_flag() -> None:
    src = _src()
    entry = src[src.index("void commandAction(char *umsg_text, bool ble)\n{") :][:700]
    assert "cmdPhoneScope(ble);" in entry
    assert "~CmdPhoneScope() { s_cmdFromPhone = prev; }" in entry


def test_store_refusals_keep_the_log_line_and_answer_the_phone() -> None:
    src = _src()
    for key in ("storetime", "storeslots"):
        i = src.index(f'Serial.printf("[ERR];{key};%d not between')
        assert "cmdRefusePhone(why);" in src[i : i + 400], key
