"""Wiring of the MeshCom 5 send phase (MC5-PIGGY-01): what the host test of the pure sequence cannot see."""

from pathlib import Path

SRC = Path(__file__).resolve().parents[2] / "src"
MAIN = (SRC / "esp32/esp32_main.cpp").read_text(encoding="utf-8")


def body(text: str, head: str) -> str:
    start = text.index(head)
    return text[start : text.index("\n}\n", start)]


def test_radio_commands_do_not_touch_the_chip_during_a_send() -> None:
    cmd = (SRC / "command_functions.cpp").read_text(encoding="utf-8")
    assert cmd.count("            applyRadioSettings();") == 5
    guard = body(cmd, "static void applyRadioSettings(void)")
    assert guard.index("serialLoraTxBusy() || mc5PhaseActive()") < guard.index(
        "lora_setchip_meshcom()"
    )


def test_failed_start_ends_once_and_failed_profile_never_sends() -> None:
    begin = body(MAIN, "static bool mc5PhaseBegin(void)")
    assert "profileOk && radio.startTransmit(" in begin
    tail = begin[begin.index("mc5PhaseEnd(false);") :]
    assert tail.index("return false;") < tail.index("mc5LogTx(")
    assert "return true;" not in tail


def test_nothing_else_runs_while_the_phase_is_active() -> None:
    step = body(MAIN, "static void loraTxStep(bool fromWait)")
    assert step.index("mc5PhaseActive()") < step.index("TX_WATCHDOG_MS")
    assert "mc5PhaseActive()" in body(MAIN, "bool loraRxDisarmForScan(void)")


def test_every_send_end_applies_the_idle_profile() -> None:
    assert "lora_setchip_meshcom();" in body(MAIN, "static void mc5ApplyIdle(void)")
    assert "lora_setchip_meshcom();" in body(MAIN, "static void mc5PhaseEnd(bool sent)")
