"""Wiring of the MeshCom 5 send phase (MC5-PIGGY-01): what the host test of the pure sequence cannot see."""

import os
from pathlib import Path

# MC5_SRC_DIR: the red-run check points the tests at a copy of src/ with one wire cut (never needed otherwise).
SRC = Path(os.environ.get("MC5_SRC_DIR") or Path(__file__).resolve().parents[2] / "src")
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


# ---- RAK4631 / nRF52 (wave 3) ----------------------------------------------------------------------------------------------

NRF_MAIN = (SRC / "nrf52/nrf52_main.cpp").read_text(encoding="utf-8")
NRF_RADIO = (SRC / "nrf52/nrf52_radio.cpp").read_text(encoding="utf-8")
LORA = (SRC / "lora_functions.cpp").read_text(encoding="utf-8")
RADIO = (SRC / "mc5_radio.cpp").read_text(encoding="utf-8")
HDR = (SRC / "mc5_radio.h").read_text(encoding="utf-8")
SETCHIP = (SRC / "lora_setchip.cpp").read_text(encoding="utf-8")


def test_nrf_idle_profile_is_restored_before_the_receive_starts() -> None:
    fin = body(NRF_RADIO, "static void mc5NrfFinish(bool chipTouched)")
    assert fin.index("mc5NrfApply(mc5Listen5()") < fin.index("startRadioReceive()")
    # the guard in startRadioReceive() opens (state IDLE) only after the restore, and the gates open last
    assert fin.index("mc5NrfApply(mc5Listen5()") < fin.index("g_mc5NrfState = MC5N_IDLE")
    assert fin.index("csma_reset();") < fin.index("tx_is_active = false;")
    # the central guard also restores the idle profile when a MeshCom 4 scan left the chip in it
    guard = body(NRF_RADIO, "bool mc5NrfReceiveGuard(void)")
    assert "mc5NrfApply(want == 5" in guard
    assert "g_mc5NrfProfile" in guard


def test_nrf_start_radio_receive_is_guarded_centrally() -> None:
    rx = body(NRF_RADIO, "void startRadioReceive()")
    assert rx.index("mc5NrfReceiveGuard()") < rx.index("Radio.Rx")
    assert rx.index("mc5NrfReceiveGuard()") < rx.index("Radio.RxBoosted")
    guard = body(NRF_RADIO, "bool mc5NrfReceiveGuard(void)")
    # the receive is not lost: it stays pending and the phase end starts it
    assert guard.index("mc5NrfInPhase(g_mc5NrfState)") < guard.index("bPendingRadioRx = true;")
    assert guard.index("bPendingRadioRx = true;") < guard.index("return true;")
    fin = body(NRF_RADIO, "static void mc5NrfFinish(bool chipTouched)")
    assert "startRadioReceive();" in fin


def test_nrf_interrupt_side_does_not_touch_the_chip() -> None:
    done = body(LORA, "void OnTxDone(void)")
    assert done.index("mc5NrfOnTxDone()") < done.index("startRadioReceive()")
    assert done.index("mc5NrfOnTxDone()") < done.index("lora_setchip_meshcom()")
    assert done.index("mc5NrfOnTxDone()") < done.index("tx_is_active = false;")
    timeout = body(LORA, "void OnTxTimeout(void)")
    assert timeout.index("mc5NrfOnTxTimeout()") < timeout.index("startRadioReceive()")
    assert timeout.index("mc5NrfOnTxTimeout()") < timeout.index("tx_is_active = false;")
    for fn in ("bool mc5NrfOnTxDone(void)", "bool mc5NrfOnTxTimeout(void)"):
        irq = body(RADIO, fn)
        for chip in ("Radio.", "lora_setchip", "startRadioReceive", "mc5NrfApply", "tx_is_active"):
            assert chip not in irq, (fn, chip)
    # the stamp is written before the state the loop reacts to
    assert body(RADIO, "bool mc5NrfOnTxDone(void)").index("mc5StampSendIrq()") < body(
        RADIO, "bool mc5NrfOnTxDone(void)"
    ).index("g_mc5NrfState = n;")


def test_nrf_copy_switch_is_not_a_chip_reset() -> None:
    for fn in (
        "static bool mc5NrfApplyCopy(void)",
        "static void mc5NrfApply(bool five, uint32_t txTimeoutMs)",
    ):
        sw = body(NRF_RADIO, fn)
        assert "RadioInit" not in sw and "lora_setchip" not in sw
        assert "Radio.SetCustomSyncWord" in sw
    assert "Radio.SetRxConfig" in body(
        NRF_RADIO, "static void mc5NrfApply(bool five, uint32_t txTimeoutMs)"
    )
    begin = body(NRF_RADIO, "static void mc5NrfBegin(void)")
    # the state tells the two send-done interrupts apart: set before the copy is sent
    assert begin.index("g_mc5NrfState = MC5N_MC5_AIR;") < begin.index("Radio.Send(g_mc5.copy")
    assert begin.index("mc5NrfApplyCopy()") < begin.index("Radio.Send(g_mc5.copy")
    assert begin.index("mc5SeqStartResult(") > begin.index("Radio.Send(g_mc5.copy")


def test_nrf_service_runs_first_and_owns_the_pass() -> None:
    step = body(NRF_MAIN, "static void nrf52LoraTxStep(void)")
    assert step.index("if(mc5NrfService())") < step.index("iReceiveTimeOutTime > 0")
    assert step.index("if(mc5NrfService())") < step.index("Radio.StartCad();")
    svc = body(NRF_RADIO, "bool mc5NrfService(void)")
    # the flag is true for a whole web request: testing it here left the node deaf until the page was out
    code = "\n".join(ln.split("//")[0] for ln in svc.splitlines())
    assert "bSPI_ETH_Active" not in code
    # an APRS profile that OnTxDone could not leave is left here, before the next send
    assert code.index("bSetLoRaAPRS") < code.index("lora_setchip_meshcom();")
    assert "MC5N_MC5_FAIL && (uint32_t)(millis() - g_mc5IrqMs) < 10" in code
    assert svc.index("static bool busy") < svc.index(
        "busy = true;"
    )  # no re-entrancy from the nested web call
    assert "mc5SeqStep(" in svc and "MC5S_END_DEADLINE" in svc and "g_mc5.deadline++" in svc


def test_nrf_every_channel_scan_is_in_the_mc4_profile() -> None:
    assert NRF_MAIN.count("Radio.StartCad();") == 3
    assert NRF_MAIN.count("mc5NrfEnterMc4();") == 3
    pos = 0
    for _ in range(3):
        cad = NRF_MAIN.index("Radio.StartCad();", pos)
        enter = NRF_MAIN.rindex("mc5NrfEnterMc4();", 0, cad)
        assert 0 < cad - enter < 400
        pos = cad + 1
    sending = body(RADIO, "void mc5NrfMc4Sending(const uint8_t *frame, size_t len)")
    assert sending.index("mc5NrfEnterMc4()") < sending.index("g_mc5NrfState = MC5N_MC4_AIR;")


def test_nrf_mc4_send_arms_the_phase_and_the_loop_converts_after_it() -> None:
    msg = LORA[LORA.index('logRadioTx(sendlng, "msg");') :]
    msg = msg[: msg.index("#else")]
    assert msg.index("mc5NrfMc4Sending(lora_tx_buffer") < msg.index("Radio.Send(lora_tx_buffer")
    # tracks and LoRa APRS frames never arm it
    assert "mc5NrfMc4Sending" not in LORA[: LORA.index('logRadioTx(sendlng, "msg");')]
    step = body(NRF_MAIN, "static void nrf52LoraTxStep(void)")
    assert step.index("_tx_ok = doTX();") < step.index("mc5NrfConvert();")
    conv = body(RADIO, "void mc5NrfConvert(void)")
    assert (
        "MC5N_TXDONE4" in conv
    )  # a send-done before the conversion ended: still converted, the loop decides


def test_nrf_radio_commands_wait_for_the_send_and_apply_afterwards() -> None:
    cmd = (SRC / "command_functions.cpp").read_text(encoding="utf-8")
    guard = body(cmd, "static void applyRadioSettings(void)")
    assert guard.index("tx_is_active || mc5PhaseActive()") < guard.index("g_mc5NrfDirty = true;")
    assert guard.index("g_mc5NrfDirty = true;") < guard.index("lora_setchip_meshcom();")
    svc = body(NRF_RADIO, "bool mc5NrfService(void)")
    assert svc.index("g_mc5NrfDirty") < svc.index("lora_setchip_meshcom()")
    assert "g_mc5NrfDirty" in body(NRF_RADIO, "static void mc5NrfFinish(bool chipTouched)")


def test_nrf_only_the_rak4631_and_the_idle_profile_follows_listen() -> None:
    assert "!defined(BOARD_HELTEC_T114) && !defined(BOARD_T_ECHO)" in HDR
    assert "!defined(BOARD_FAKETEC_V4)" in HDR
    meshcom = body(SETCHIP, "bool lora_setchip_meshcom()")
    # below SF8 the node listens for 4 again instead of leaving the chip on the old settings
    assert meshcom.index("g_mc5.listen = 4;") < meshcom.index("RadioInit();")
    assert "return false;" not in meshcom[: meshcom.index("RadioInit();")]
    aprs = body(SETCHIP, "bool lora_setchip_aprs()")
    assert "g_mc5NrfProfile = 0;" in aprs


def test_nrf_profile_switch_never_prints() -> None:
    # it runs inside critical sections, where a full USB buffer would hang the node
    for fn in (
        "static void mc5NrfApply(bool five, uint32_t txTimeoutMs)",
        "static bool mc5NrfApplyCopy(void)",
        "static int8_t mc5NrfPower(void)",
    ):
        code = "\n".join(ln.split("//")[0] for ln in body(NRF_RADIO, fn).splitlines())
        assert "print" not in code and "getPower()" not in code


def test_nrf_loop_polls_fast_while_a_send_or_its_copy_runs() -> None:
    # measured 2026-12-18: with the normal 100 ms loop delay the copy started 54 to 102 ms after the send
    fast = NRF_MAIN.index("if(g_mc5NrfState != MC5N_IDLE && _dl_ms > 5UL)")
    assert NRF_MAIN.index("csmaLoopDelayMs(_dl_ip, _dl_df)") < fast
    assert fast < NRF_MAIN.index("delay(_dl_ms);", fast)
