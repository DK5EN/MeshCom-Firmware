"""src/esp32/idf_override/idf_unused.c leaves library parts out of the ESP32 image. These tests turn red when a reason ends."""

import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CODE = (ROOT / "src/esp32/idf_override/idf_unused.c").read_text()


def _sources() -> list[Path]:
    return [p for p in (ROOT / "src").rglob("*") if p.suffix in {".c", ".cpp", ".h"} and p.name != "idf_unused.c"]


def test_no_tls_server_in_the_firmware() -> None:
    assert "int mbedtls_ssl_handshake_server_step(" in CODE
    users = [p.name for p in _sources() if re.search(r"MBEDTLS_SSL_IS_SERVER|esp_https_server|httpd_ssl_", p.read_text(errors="replace"))]
    assert users == [], f"a TLS server needs ssl_srv.c again: {users}"


def test_no_partition_table_has_room_for_a_core_dump() -> None:
    assert "void esp_core_dump_to_flash(" in CODE
    sizes = []
    for table in ROOT.glob("*.csv"):
        for line in table.read_text().splitlines():
            field = [f.strip() for f in line.split(",")]
            if len(field) > 4 and field[2] == "coredump":
                sizes.append((table.name, field[4]))
    assert sizes, "no partition table found"
    assert all(size == "4K" for _, size in sizes), f"a core dump could be stored now: {sizes}"
