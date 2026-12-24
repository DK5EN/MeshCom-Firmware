"""Regression pins for the AppLink platform glue (LIVE-05)."""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "test" / "golden"))
import command_source  # noqa: E402  (see sys.path above)
COMMANDS = "the command code"  # src/command_functions.cpp and src/commands/


def test_esp32_glue_never_ignores_mc_random_fill_result():
    # A statement that starts with mcRandomFill( drops the bool: on TRNG failure the nonce would be
    # uninitialised stack bytes and the challenge predictable (audit LIVE-05).
    src = (ROOT / "src" / "esp32" / "applink_esp32.cpp").read_text()
    bad = []
    for no, line in enumerate(src.splitlines(), 1):
        if re.match(r"\s*mcRandomFill\(", line):
            bad.append(no)
    assert not bad, f"mcRandomFill() result unused at line(s) {bad}"
    assert "mcRandomFill(" in src


# Contract 3.3 (v1.1): every deliberate drop of the AppLink session sends a bye first. A new reboot or
# sleep site without it shows the app a bare 1006. (file, call text, minimum count)
BYE_SITES = [
    (COMMANDS, 'applinkCloseEx(1001, "reboot", 15', 1),  # --reboot; --cleanflash goes through rebootAuto
    (COMMANDS, 'applinkCloseEx(1001, "ota"', 1),  # auRebootToSafeboot
    (COMMANDS, 'applinkCloseEx(1001, "deepsleep"', 1),
    ("src/esp32/esp32_main.cpp", 'applinkCloseEx(1001, "reboot", 15', 1),  # rebootAuto
    ("src/nrf52/nrf52_main.cpp", 'applinkCloseEx(1001, bEnterDfu ? "ota" : "reboot"', 1),  # rebootAuto, --dfu
    ("src/phone_commands.cpp", 'applinkCloseEx(4409, "takeover", 0, "ble"', 1),
    ("src/esp32/applink_esp32.cpp", '4409, "takeover", 0, "lan"', 1),
]


def test_every_session_drop_sends_a_bye():
    missing = []
    for rel, call, n in BYE_SITES:
        text = command_source.source() if rel == COMMANDS else (ROOT / rel).read_text()
        got = text.count(call)
        if got < n:
            missing.append(f"{rel}: {call!r} x{got}, want >= {n}")
    assert not missing, "bye missing before a session drop:\n" + "\n".join(missing)


def test_esp32_close_waits_for_the_bye_before_returning():
    # Callers restart or deep-sleep right after applinkCloseEx (advisor W1): the ESP32 glue must give
    # lwIP time to send the queued bye and close frame.
    src = (ROOT / "src" / "esp32" / "applink_esp32.cpp").read_text()
    body = src.split("void applinkCloseEx(", 1)[1].split("\n}\n", 1)[0]
    assert "delay(" in body, "applinkCloseEx returns before the bye can leave"


# LIVE-HAZ-01 A1: several texts handed over before the main loop sent the first one overwrite each other
# in the single textbuff_phone. The BLE drain stops while one is pending, the AppLink glue holds the rest.
def test_ble_drain_loops_stop_while_a_phone_text_is_pending():
    for rel in ("src/esp32/esp32_main.cpp", "src/nrf52/nrf52_main.cpp"):
        src = (ROOT / rel).read_text()
        assert "while (bleQueue != NULL && !hasMsgFromPhone && xQueueReceive(bleQueue, &bleItem, 0) == pdTRUE)" in src, rel


def test_glue_holds_rx_remainder_while_a_phone_text_is_pending():
    for rel in ("src/esp32/applink_esp32.cpp", "src/nrf52/applink_nrf52.cpp"):
        src = (ROOT / rel).read_text()
        assert re.search(r"io->rxHold\s*=\s*\w+;", src), rel
        hold = re.search(r"static bool \w*[rR]xHold\([^)]*\)\s*\{[^}]*return hasMsgFromPhone;", src)
        assert hold, f"{rel}: rxHold must return hasMsgFromPhone"
        assert "size_t used = alConnRx(" in src, rel
        assert "memmove(s_mem->rx, s_mem->rx + used" in src, rel
        assert "s_rxLeft" in src and "!hasMsgFromPhone" in src, rel
        assert "s_rxLeft = 0" in src, f"{rel}: the remainder must be dropped when the slot closes"
    esp = (ROOT / "src/esp32/applink_esp32.cpp").read_text()
    # the held remainder is fed only while no text is pending: alWsRx checks rxHold after onFrame, so an
    # unconditional feed delivers one more frame over the pending textbuff_phone
    assert re.search(
        r"else if \(!hasMsgFromPhone\)\s*\{\s*size_t used = alConnRx\(&s_mem->conn\[s_rxSlot\], s_mem->rx, s_rxLeft", esp
    ), "esp32: remainder fed without the !hasMsgFromPhone hold"
    # a text frame that ends exactly at the end of a read leaves no remainder, so the pending flag itself must
    # stop the next recv (advisor W2 item 1)
    assert "&& !s_rxLeft && !hasMsgFromPhone;" in esp, "esp32: no recv while a remainder is held or a text is pending"
    nrf = (ROOT / "src/nrf52/applink_nrf52.cpp").read_text()
    assert "if (s_rxLeft && !hasMsgFromPhone)" in nrf, "nrf52: remainder fed without the !hasMsgFromPhone hold"
    assert "s_rxLeft ? 0 : cl.available()" in nrf, "nrf52: no read while a remainder is held"
    assert re.search(r"sr == SnSR::CLOSE_WAIT && cl\.available\(\) <= 0 && !s_rxLeft", nrf), \
        "nrf52: a half-close must not drop held texts"


def test_lockout_tick_called_by_both_glues():
    # every pass, before any early return: a glue that is off or offline for weeks must still prune (advisor W2 item 2)
    for rel in ("src/esp32/applink_esp32.cpp", "src/nrf52/applink_nrf52.cpp"):
        src = (ROOT / rel).read_text()
        body = src[src.index("void applinkLoop()"):]
        service = "alLockoutService(&s_lock, s_mem != nullptr, millis());"
        assert service in body, rel
        assert body.index(service) < body.index("return;"), f"{rel}: tick after an early return"
        assert "s_lockTickAt" not in src, f"{rel}: the signed-delta tick timer stalls after 2^31 ms"
    # the service prunes: alLockoutService() -> alLockoutShouldFree() -> alLockoutTick()
    auth = (ROOT / "src/applink_auth.h").read_text()
    decide = auth[auth.index("static inline bool alLockoutShouldFree("):]
    assert "alLockoutTick(l, now_ms);" in decide[:decide.index("\n}\n")]
    serve = auth[auth.index("static inline void alLockoutService("):]
    assert "alLockoutShouldFree(*l, mem_present, now_ms)" in serve[:serve.index("\n}\n")]


def test_trng_refusal_log_has_no_failure_counter():
    src = (ROOT / "src/esp32/applink_esp32.cpp").read_text()
    assert "s_nonceFail" not in src
    assert "app.fail why=trng" in src  # the refusal itself stays


def test_applink_off_over_applink_queues_no_json_for_the_next_owner():
    body = command_source.handler("applink off").split("return CMD_DONE;", 1)[0]
    assert "phoneLinkOwnedBy(&g_phoneLink, PL_NET)" in body
    assert re.search(r"if\(ctx\.ble && !_viaNet\)\s*sendApplinkJson\(\);", body)
    assert re.search(r"if\(ctx\.ble && !_viaNet\)\s*sendNodeSetting\(\);", body), "node settings queued for the next owner"
    # the owner is read before applinkApplySetting() closes the session
    assert body.index("_viaNet =") < body.index("applinkApplySetting()")


def test_esp32_recv_loop_rotates_its_start_slot():
    # W8: with a held remainder, slot 0 was recv'd first on every pass, so a busy client on slot 0 starved the
    # login of a client on slot 1. The start slot rotates; a drained hold hands the next pass to the following slot.
    esp = (ROOT / "src/esp32/applink_esp32.cpp").read_text()
    body = esp[esp.index("void applinkLoop()"):]
    assert "static uint8_t s_rxNext" in esp, "esp32: rotating start slot missing"
    assert re.search(r"for \(int n = 0; n < AL_SLOTS; n\+\+\)\s*\{\s*int i = \(s_rxNext \+ n\) % AL_SLOTS;", body), \
        "esp32: recv loop does not start at s_rxNext"
    assert "s_rxNext = (uint8_t)((s_rxSlot + 1) % AL_SLOTS);" in body, "esp32: a drained hold must hand over to the next slot"
    assert "s_rxNext = (uint8_t)((s_rxNext + 1) % AL_SLOTS);" in body, "esp32: start slot not advanced per pass"
    # alConnPoll stays inside the rotation: exactly once per slot per pass
    assert body.count("alConnPoll(&s_mem->conn[i], now);") == 1
