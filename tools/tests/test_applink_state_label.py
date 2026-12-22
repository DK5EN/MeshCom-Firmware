"""AppLink with a cleared password reads the same everywhere. Fork issue #4 (2026-12-12): after clearing the node
password the web Info still said "AppLink: on" while "--applink" said "AppLink off (no password)". The firmware keeps
the "on" setting on purpose (contract state nopw, it resumes once a password is set); both surfaces now say
"on, stopped: no password" (APPLINK-STATE-01)."""

import os
import re
import sys
from pathlib import Path

ROOT = Path(os.environ.get("MC_TEST_ROOT", Path(__file__).resolve().parents[2]))
sys.path.insert(0, str(ROOT / "test" / "golden"))
import command_source  # noqa: E402  (see sys.path above)


def _read(rel: str) -> str:
    return (ROOT / rel).read_text(encoding="utf-8")


def test_info_line_uses_the_state_label() -> None:
    web = _read("src/web_functions/web_functions.cpp") + _read("src/web_functions/web_page_info.cpp")  # WEB-UI-02: info page split out
    assert 'web_client.printf("App Link: %s<br>", applinkStateLabel());' in web
    assert '"AppLink: %s<br>", (bAPPLINK ?' not in web


def test_state_label_names_the_stopped_state() -> None:
    src = command_source.source()
    body = src[src.index("const char *applinkStateLabel(void)\n{") :][:600]
    off = body.index('if(!bAPPLINK)\n        return "off";')
    nopw = body.index('if(!applinkPasswordSet())\n        return "on, stopped: no password";')
    assert off < nopw < body.index('return "on";')


def test_console_status_agrees_with_the_contract() -> None:
    for rel in ("src/esp32/applink_esp32.cpp", "src/nrf52/applink_nrf52.cpp"):
        src = _read(rel)
        assert "AppLink off (no password)" not in src, rel
        assert re.search(r'"AppLink on, stopped: no password"', src), rel
