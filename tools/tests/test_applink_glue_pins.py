"""Regression pins for the AppLink platform glue (LIVE-05)."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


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
    ("src/command_functions.cpp", 'applinkCloseEx(1001, "reboot", 15', 2),  # --cleanflash, --reboot
    ("src/command_functions.cpp", 'applinkCloseEx(1001, "ota"', 1),  # auRebootToSafeboot
    ("src/command_functions.cpp", 'applinkCloseEx(1001, "deepsleep"', 1),
    ("src/esp32/esp32_main.cpp", 'applinkCloseEx(1001, "reboot", 15', 1),  # rebootAuto
    ("src/nrf52/nrf52_main.cpp", 'applinkCloseEx(1001, bEnterDfu ? "ota" : "reboot"', 1),  # rebootAuto, --dfu
    ("src/phone_commands.cpp", 'applinkCloseEx(4409, "takeover", 0, "ble"', 1),
    ("src/esp32/applink_esp32.cpp", '4409, "takeover", 0, "lan"', 1),
]


def test_every_session_drop_sends_a_bye():
    missing = []
    for rel, call, n in BYE_SITES:
        got = (ROOT / rel).read_text().count(call)
        if got < n:
            missing.append(f"{rel}: {call!r} x{got}, want >= {n}")
    assert not missing, "bye missing before a session drop:\n" + "\n".join(missing)


def test_esp32_close_waits_for_the_bye_before_returning():
    # Callers restart or deep-sleep right after applinkCloseEx (advisor W1): the ESP32 glue must give
    # lwIP time to send the queued bye and close frame.
    src = (ROOT / "src" / "esp32" / "applink_esp32.cpp").read_text()
    body = src.split("void applinkCloseEx(", 1)[1].split("\n}\n", 1)[0]
    assert "delay(" in body, "applinkCloseEx returns before the bye can leave"
