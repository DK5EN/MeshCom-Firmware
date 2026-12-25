"""A command file that uses WiFi includes <WiFi.h> itself.

Most boards pull the header in through another library; E22_XML-DevKitC does not, and its build broke (2026-12-25).
"""

import re
from pathlib import Path

COMMANDS = Path(__file__).resolve().parents[2] / "src" / "commands"


def test_wifi_users_include_the_header() -> None:
    users = [p for p in sorted(COMMANDS.glob("*.cpp")) if re.search(r"\bWiFi\.\w", p.read_text(encoding="utf-8"))]
    assert users, "no command file uses WiFi any more: drop this test"
    missing = [p.name for p in users if "#include <WiFi.h>" not in p.read_text(encoding="utf-8")]
    assert not missing, f"add #include <WiFi.h> (ESP32 only) to: {missing}"
