"""A refused command argument reaches the phone. 2026-12-12: "--wifitxpower 25" from the app was refused with a
printfdeb() line only (serial and net console); the phone saw nothing and could not tell refused from accepted.
CMD-REFUSE-01: every range or not-a-number refusal of a console command goes through cmdRefuse(), which also sends
the text as a "response" frame when the command came over the phone link."""

import os
import re
import sys
from pathlib import Path

ROOT = Path(os.environ.get("MC_TEST_ROOT", Path(__file__).resolve().parents[2]))
sys.path.insert(0, str(ROOT / "test" / "golden"))
import command_source  # noqa: E402  (see sys.path above)

# Refusals that already answer the phone with the command echo (cmdPosRange, --setalt): left as they are.
ECHOING = ("%s out of range (%s), ignored", "alt out of range (-1000..40000 m, -1 = not set), ignored")
REFUSAL = re.compile(r'printfdeb\("[^"]*(?:not between|out of range|is not a number|must be 11 or 22)')


def _src() -> str:
    return command_source.source()


def test_no_range_refusal_goes_to_serial_only() -> None:
    left = [
        line.strip()
        for line in _src().splitlines()
        if REFUSAL.search(line) and not any(e in line for e in ECHOING)
    ]
    assert left == [], f"refusals that never reach the phone: {left}"


def test_wifitxpower_refusal_uses_the_helper() -> None:
    block = command_source.handler("wifitxpower ")
    assert re.search(r'cmdRefuse\("wifitxpower %i not between', block)
    assert 'if(!cmdNumber(ctx, "wifitxpower", &' in block


def test_not_a_number_goes_through_the_helper() -> None:
    src = _src()
    body = src[src.index("void cmdArgNotNumber(const char *label, const char *arg)\n{") :][:200]
    assert 'cmdRefuse("%s: <%s> is not a number' in body
    # every number read refuses through it
    checked = src[src.index("static bool cmdNumberChecked(") :]
    assert "cmdArgNotNumber(label, arg);" in checked[: checked.index("\n}\n")]
    reads = re.findall(r"^bool cmdNumber\w*\([^;{]*\)\n\{.*?^\}", src, re.S | re.M)
    assert len(reads) == 4
    assert all("return cmdNumberChecked(" in r for r in reads)


def test_helper_answers_the_phone_only_for_phone_commands() -> None:
    src = _src()
    phone = src[src.index("void cmdRefusePhone(char *text)\n{") :][:500]
    assert re.search(r"if\(!s_cmdFromPhone\)\s*return;", phone)
    assert "addBLECommandBack(text);" in phone
    helper = src[src.index("void cmdRefuse(const char *fmt, ...)\n{") :][:400]
    assert 'printfdeb("%s", buf);' in helper and "cmdRefusePhone(buf);" in helper


def test_command_action_scopes_the_phone_flag() -> None:
    src = _src()
    entry = src[src.index("void commandAction(char *umsg_text, bool ble)\n{") :][:700]
    assert "cmdPhoneScope(ble);" in entry
    scope = src[src.index("struct CmdPhoneScope\n{") :][:300]
    assert "~CmdPhoneScope() { s_cmdFromPhone = prev; }" in scope
    # a refused command of a line with several answers the phone too
    chained = src[src.index("static void runChained(") :][:400]
    assert chained.index("CmdPhoneScope phone(ble);") < chained.index("cmdRefuse(")


def test_store_refusals_keep_the_log_line_and_answer_the_phone() -> None:
    src = _src()
    for key in ("storetime", "storeslots"):
        i = src.index(f'Serial.printf("[ERR];{key};%d not between')
        assert "cmdRefusePhone(why);" in src[i : i + 400], key


def test_an_unknown_gateway_server_answers_the_phone_with_reason_and_settings() -> None:
    # GW-REFUSE-01 (P-0657): the refusal was printed on the console only, the app said "saved" and kept showing the code
    block = command_source.handler("gateway srv ")
    refusal = block[block.index("if(!_gwok)") : block.index("node_gwsrv, sizeof")]
    assert 'cmdRefuse("Gateway-Server fault' in refusal and "printfdeb" not in refusal
    assert "ctx.wantNode = ctx.ble;" in refusal and "return CMD_TAIL;" in refusal


def test_web_setup_shows_the_refusal_text() -> None:
    # WEB-WHY-01 (P-0659): "Value could not be set." without a reason
    web = (ROOT / "src/web_functions/web_setup.cpp").read_text()
    row = web[web.index("const WsParam *wsRow = wsFindParam(setupData->paramName);") :][:1200]
    assert row.index("cmdRefusalClear();") < row.index("commandAction(message_text") < row.index("setupData->why = cmdRefusalText();")
    helper = _src()[_src().index("void cmdRefuse(const char *fmt, ...)\n{") :][:400]
    assert "s_cmdLastRefusal" in helper
