"""A refused web switch says why. 2026-12-11: "AppLink on" without a node password answered only
"Value could not be set."; the console had the reason. One helper (applinkOnRefusal) feeds the
console text and the setparam JSON "why", and mc.js shows it in the alert."""

import os
import re
import sys
from pathlib import Path

ROOT = Path(os.environ.get("MC_TEST_ROOT", Path(__file__).resolve().parents[2]))
sys.path.insert(0, str(ROOT / "test" / "golden"))
import command_source  # noqa: E402  (see sys.path above)


def _read(rel: str) -> str:
    return (ROOT / rel).read_text(encoding="utf-8")


def test_console_applink_on_uses_the_shared_refusal() -> None:
    assert "const char *applinkOnRefusal(void)" in command_source.source()
    assert "applinkOnRefusal()" in command_source.handler("applink on")


def test_setparam_answers_why_for_a_refused_applink_on() -> None:
    src = _read("src/web_functions/web_functions.cpp")
    assert re.search(r'paramName == "applink" && param_value == "on"\)\s*\{\s*const char \*why = applinkOnRefusal\(\);', src)
    assert 'doc["why"] = setupData.why;' in src


def test_gui_alert_shows_the_why() -> None:
    js = _read("src/web_functions/web/mc.js")
    assert "\"Value could not be set: \"+jsonResponse['why']" in js
