"""Wiring of the MeshCom 5 send phase (MC5-PIGGY-01): what the host test of the pure sequence cannot see."""

import os
import re
import sys
from pathlib import Path

# MC5_SRC_DIR: the red-run check points the tests at a copy of src/ with one wire cut (never needed otherwise).
SRC = Path(os.environ.get("MC5_SRC_DIR") or Path(__file__).resolve().parents[2] / "src")
MAIN = (SRC / "esp32/esp32_main.cpp").read_text(encoding="utf-8")

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "test" / "golden"))
import command_source  # noqa: E402  (see sys.path above)

# the command code of that tree: src/command_functions.cpp and src/commands/
COMMANDS = "\n".join((SRC / f.relative_to(command_source.ROOT / "src")).read_text(encoding="utf-8")
                     for f in command_source.source_files())


def body(text: str, head: str) -> str:
    start = text.index(head)
    return text[start : text.index("\n}\n", start)]


def test_radio_commands_do_not_touch_the_chip_during_a_send() -> None:
    assert len(re.findall(r"^\s+applyRadioSettings\(\);", COMMANDS, re.M)) == 5
    guard = body(COMMANDS, "static void applyRadioSettings(void)")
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
        "static bool mc5NrfApplyCopy(uint32_t txTimeoutMs)",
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
    assert begin.index("mc5NrfApplyCopy(mc5TxTimeoutMs(air))") < begin.index(
        "Radio.Send(g_mc5.copy"
    )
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


def test_nrf_every_channel_scan_sets_its_profile_first() -> None:
    # three scan starts; each one puts the chip in the profile of that scan right before StartCad
    assert NRF_MAIN.count("Radio.StartCad();") == 4
    assert NRF_MAIN.count("mc5NrfCadProfile(s_cadProf);") == 3
    assert (
        NRF_MAIN.count("mc5NrfEnterMc4();") == 3
    )  # listening for 4 double-check, the helper, and the send
    pos = 0
    for _ in range(4):
        cad = NRF_MAIN.index("Radio.StartCad();", pos)
        enter = max(
            NRF_MAIN.rindex("mc5NrfEnterMc4();", 0, cad),
            NRF_MAIN.rindex("mc5NrfCadProfile(", 0, cad),
        )
        assert 0 < cad - enter < 400
        pos = cad + 1
    sending = body(RADIO, "void mc5NrfMc4Sending(const uint8_t *frame, size_t len)")
    assert sending.index("mc5NrfEnterMc4()") < sending.index("g_mc5NrfState = MC5N_MC4_AIR;")


def _nrf_scan() -> str:
    step = body(NRF_MAIN, "static void nrf52LoraTxStep(void)")
    return step[step.index("Start CAD scan") :]


def test_nrf_listen5_scans_mc4_then_mc5_then_sends_in_mc4() -> None:
    scan = _nrf_scan()
    # the gate starts in MeshCom 4, the next scan is MeshCom 5 and decided by the pure function, before the stale recheck
    # (an own frame of types 16 to 31 goes out in the MeshCom 5 profile: its only scan is the MeshCom 5 one)
    first = "s_cadProf = s_appCycle ? MC5_SCAN_LAST : MC5_SCAN_FIRST;"
    assert scan.index(first) < scan.index("Radio.StartCad();")
    nxt = scan.index("mc5ScanNext(s_cadProf, false) == MC5SN_SCAN_5")
    assert "mc5Listen5()" in scan[nxt - 40 : nxt]
    assert nxt < scan.index("csmaCadFreeNeedsRecheck(")
    nxt_body = scan[nxt : scan.index("csmaCadFreeNeedsRecheck(")]
    assert nxt_body.index("s_cadProf = MC5_SCAN_LAST;") < nxt_body.index(
        "mc5NrfCadProfile(s_cadProf);"
    )
    assert nxt_body.index("mc5NrfCadProfile(s_cadProf);") < nxt_body.index("Radio.StartCad();")
    assert "cad_recheck_used = false;" in nxt_body  # the last scan keeps its own fresh-scan recheck
    # the stale recheck repeats the scan that ended, in its own profile
    stale = scan[scan.index("csmaCadFreeNeedsRecheck(") :]
    assert stale.index("mc5NrfCadProfile(s_cadProf);") < stale.index("Radio.StartCad();")
    # free in both: back to MeshCom 4 right before the send
    assert scan.index("mc5NrfEnterMc4();", scan.index("csma_reset();")) < scan.index(
        "_tx_ok = doTX();"
    )


def test_nrf_listen5_has_no_double_check() -> None:
    scan = _nrf_scan()
    cond = scan[scan.index("#if MC5_NRF\n                else if(!_cad_dc") :][:200]
    assert (
        "else if(!_cad_dc && !mc5Listen5())" in cond
    )  # a detection while listening for 5 goes to the back-off at once
    assert (
        "#else\n                else if(!_cad_dc)\n" in scan
    )  # listening for 4 and no-flag builds: as before
    # the back-off ends in the receive, which restores the idle profile through the guard
    busy = scan[scan.index("Double-check confirmed busy") :]
    assert busy.index("cad_attempt++;") < busy.index("startRadioReceive();")


def test_nrf_cad_parameters_follow_the_profile() -> None:
    apply = body(NRF_RADIO, "static void mc5NrfApply(bool five, uint32_t txTimeoutMs)")
    assert "Radio.SetCadParams(" in apply and "mc5CadDetPeak((uint8_t)sf" in apply
    # the library's SetCadParams leaves its cached mode at CAD: SetTxConfig (Standby first) behind it corrects it
    assert apply.index("Radio.SetCadParams(") < apply.index("Radio.SetTxConfig(")
    scan = body(NRF_RADIO, "void mc5NrfScanProfile(uint8_t prof)")
    assert scan.index("mc5NrfInPhase(g_mc5NrfState)") < scan.index("mc5NrfApply(")
    assert "g_mc5NrfProfile != 0" in scan
    meshcom = body(SETCHIP, "bool lora_setchip_meshcom()")
    assert "mc5CadDetPeak((uint8_t)MCP_SF, RADIOLIB_SX126X_DETPEAK)" in meshcom


def test_esp32_listen5_scans_mc4_then_mc5_without_double_check() -> None:
    scan = body(MAIN, "static bool mc5ScanListen5(void)")
    assert "mc5ScanNext(prof, r != RADIOLIB_CHANNEL_FREE)" in scan
    assert "uint8_t prof = MC5_SCAN_FIRST;" in scan and "prof = MC5_SCAN_LAST;" in scan
    one = body(MAIN, "static bool mc5ScanIn(uint8_t prof, int *r)")
    assert (
        one.count("radio.scanChannel()") == 1
    )  # one scan per profile, never a second one in the same profile
    assert (
        one.index("lora_setchip_mc4()")
        < one.index("lora_setchip_mc5()")
        < one.index("radio.scanChannel()")
    )
    # both free: MeshCom 4 again for the send; MeshCom 5 busy: already idle, no restore
    assert scan.index("MC5SN_SEND") < scan.index("lora_setchip_mc4();") < scan.index("return true;")
    assert "scanned && prof == MC5_SCAN_LAST" in scan
    loop = body(MAIN, "static void loraTxStep(bool fromWait)")
    gate = loop[loop.index("channel_free = mc5ScanListen5();") :]
    assert gate.index("else\n                {\n                #endif") < gate.index(
        "radio.scanChannel()"
    )
    assert "mc5Listen5()" in loop[loop.index("channel_free = mc5ScanListen5();") - 80 :]
    busy = gate[gate.index("// Channel busy confirmed") :]
    assert busy.index("if(!s_mc5ScanInIdle)") < busy.index("mc5ApplyIdle();")
    assert busy.index("mc5ApplyIdle();") < busy.index("radio.startReceive(")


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
    guard = body(COMMANDS, "static void applyRadioSettings(void)")
    assert guard.index("tx_is_active || mc5PhaseActive()") < guard.index("g_mc5NrfDirty = true;")
    assert guard.index("g_mc5NrfDirty = true;") < guard.index("lora_setchip_meshcom();")
    svc = body(NRF_RADIO, "bool mc5NrfService(void)")
    assert svc.index("g_mc5NrfDirty") < svc.index("lora_setchip_meshcom()")
    assert "g_mc5NrfDirty" in body(NRF_RADIO, "static void mc5NrfFinish(bool chipTouched)")


def test_firmware_defaults_listen_4_copy_on() -> None:
    # every image sends the second frame and receives MeshCom 4; the T-ETH-Elite stays out, its channel scan hangs
    assert "int      listen = 4;" in HDR
    assert "bool     copies = true;" in HDR
    assert "bool     route = true;" in HDR
    assert "!defined(BOARD_T_ETH_ELITE)" in HDR
    script = (Path(__file__).resolve().parents[2] / "tools/mc_build_defines.py").read_text()
    assert 'CPPDEFINES=[("MC5_ENABLED", "1")]' in script and '!= "native"' in script


def test_page_and_help_do_not_offer_the_switches() -> None:
    for name in ("web_functions/web_page_setup.cpp", "web_functions/web_page_info.cpp"):
        assert "g_mc5" not in (SRC / name).read_text()
    assert 'printhelp("--listen' not in COMMANDS


def test_nrf_boards_and_the_idle_profile_follows_listen() -> None:
    assert "#if MC5_ENABLED && defined(NRF52_SERIES) && defined(BOARD_RAK4630)\n" in HDR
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
        "static bool mc5NrfApplyCopy(uint32_t txTimeoutMs)",
        "static int8_t mc5NrfPower(void)",
    ):
        code = "\n".join(ln.split("//")[0] for ln in body(NRF_RADIO, fn).splitlines())
        assert "print" not in code and "getPower()" not in code


def test_nrf_loop_polls_fast_while_a_send_or_its_copy_runs() -> None:
    # measured 2026-12-18: with the normal 100 ms loop delay the copy started 54 to 102 ms after the send
    fast = NRF_MAIN.index("if(g_mc5NrfState != MC5N_IDLE && _dl_ms > 5UL)")
    assert NRF_MAIN.index("csmaLoopDelayMs(_dl_ip, _dl_df)") < fast
    assert fast < NRF_MAIN.index("delay(_dl_ms);", fast)


# ---- MeshCom 5 receive as a full node (wave 5) --------------------------------------------------------------------------------


def _divert() -> str:
    start = LORA.index("if(mc5Listen5())")
    return LORA[start : LORA.index("if(handleACK(payload, size, rssi, snr))", start)]


def test_rx_rebuilt_frame_replaces_payload_before_the_ack_and_dedup_path() -> None:
    div = _divert()
    # the frame the rest of OnRxDone reads is the rebuilt MeshCom 4 frame, not the MeshCom 5 bytes
    assert div.index("mc5OnRx(payload, size, rssi, snr, &mc4Frame, &mc4Len)") < div.index(
        "payload = mc4Frame;"
    )
    assert div.index("payload = mc4Frame;") < div.index("size = mc4Len;")
    assert LORA.index("if(mc5Listen5())") < LORA.index("if(handleACK(payload, size, rssi, snr))")
    # everything else ends OnRxDone as before, and on the RAK gives its receive slot back
    tail = div[div.index("else") :]
    assert tail.index("rxBufInUse[rxBufIndex] = false;") < tail.index("return;")
    assert "is_receiving = false;" in tail and "INSTR_ONRX_END();" in tail


def test_rx_converter_uses_the_matrix_the_own_call_and_the_own_profile() -> None:
    rx = body(
        RADIO,
        "bool mc5OnRx(const uint8_t *payload, size_t size, int rssi, int snr, uint8_t **mc4, uint16_t *mc4Len)",
    )
    assert "env.nbr = &nbrMatrix;" in rx
    assert "env.ownCall = meshcom_settings.node_call;" in rx
    assert "getMOD() & 0xF) | (meshcom_settings.node_country << 4)" in rx
    # types 16 to 31 are decided before anything is rebuilt, and never handed on
    assert rx.index("mc5RouteDecide(f)") < rx.index("mc4FromMc5(f, env")
    # the outcome line and the hand-over come last
    assert rx.index("res=handed") < rx.index("*mc4 = rebuilt;")
    # the large objects: the frame and the rebuilt buffer are static on the RAK, whose radio task runs OnRxDone
    assert "static Mc5Frame f;" in rx and "static uint8_t rebuilt[MC5_COPY_MAX];" in rx


def test_one_sync_word_for_every_mc5_profile() -> None:
    # the copy and the receiver must use the same word, on both radio libraries, also after --mc5sync
    assert "g_mc5.sync, 8, true)" in body(SETCHIP, "bool lora_setchip_mc5()")
    assert "rf_sync_n = g_mc5.sync;" in body(SETCHIP, "bool lora_setchip_meshcom()")
    assert "sync = g_mc5.sync;" in NRF_RADIO
    assert "loraSyncWordSx126x(g_mc5.sync)" in body(
        NRF_RADIO, "static bool mc5NrfApplyCopy(uint32_t txTimeoutMs)"
    )
    for src in (SETCHIP, NRF_RADIO):
        code = "\n".join(ln.split("//")[0] for ln in src.splitlines())
        assert "0x56" not in code
