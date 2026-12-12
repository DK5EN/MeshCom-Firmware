"""Structural pin for the WX table of the web UI (sub_page_wx in src/web_functions/web_functions.cpp).

The table listed only BME(P)280, BME680, MCU811, LPS33 and 1-Wire. A node with only an AHT20
showed every sensor "off" next to live Temperature/Humidity values (telegram P-0394). Every I2C
sensor that --info reports must have a row, guarded by its ENABLE_ define and fed by its on and
found flags, and the two temperature rows name their source (I2C, 1-Wire).

WX_WEB_SRC_ROOT points the test at a mutated copy of src/ (mutation proof).
"""

import os
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SRC = Path(os.environ.get("WX_WEB_SRC_ROOT", ROOT / "src"))


def _body() -> str:
    t = (SRC / "web_functions" / "web_page_wx.cpp").read_text(errors="replace")
    i = t.index("void sub_page_wx()")
    j = t.index("\n}\n", i)
    return t[i:j]


def _rows(body: str) -> dict[str, tuple[str, str, str | None]]:
    """label -> (on flag, found flag, enclosing ENABLE_ define or None)."""
    rows: dict[str, tuple[str, str, str | None]] = {}
    guard: str | None = None
    for line in body.splitlines():
        s = line.strip()
        m = re.match(r"#if defined\s*\(\s*(ENABLE_\w+)\s*\)", s)
        if m:
            guard = m.group(1)
            continue
        if s.startswith("#endif"):
            guard = None
            continue
        m = re.match(r'nrows \+= _wx_sensor_row\("([^"]+)",\s*(\w+),\s*(\w+)\);', s)
        if m:
            rows[m.group(1)] = (m.group(2), m.group(3), guard)
    return rows


def test_every_i2c_sensor_has_a_row() -> None:
    rows = _rows(_body())
    assert rows == {
        "BMP280": ("bBMPON", "bmx_found", None),
        "BME280": ("bBMEON", "bmx_found", None),
        "BME680": ("bBME680ON", "bme680_found", None),
        "SHT21": ("bSHT21ON", "sht21_found", "ENABLE_SHT21"),
        "AHT20": ("bAHT20ON", "aht20_found", "ENABLE_AHT20"),
        "MCU811": ("bMCU811ON", "mcu811_found", None),
        "INA226": ("bINA226ON", "ina226_found", "ENABLE_INA226"),
        "LPS33 (RAK)": ("bLPS33", "true", None),
        "BMP390": ("bBMP3ON", "bmp3_found", "ENABLE_BMP390"),
    }
    # alphabetical as the setup Sensors card (operator 2026-12-12; Anemometer and UV are separate blocks)
    assert list(rows) == ["AHT20", "BME280", "BME680", "BMP280", "BMP390", "INA226", "LPS33 (RAK)", "MCU811", "SHT21"]


def test_temperature_rows_name_their_source() -> None:
    body = _body()
    assert "<tr><td>Temperature (I2C)</td>" in body
    assert "<tr><td>Tout (1-Wire)</td>" in body


# ---- WEB-UI-02 wave 2: the info page follows the setup card order (src/web_functions/web_page_info.cpp) ----


def _info_body() -> str:
    t = (SRC / "web_functions" / "web_page_info.cpp").read_text(errors="replace")
    i = t.index("void sub_page_info()")
    j = t.index("\n}\n", i)
    return t[i:j]


def test_info_sections_use_the_setup_card_titles_in_setup_order() -> None:
    body = _info_body()
    titles = re.findall(r'<tr(?: id=\\"au_tr\\")?><td>([^<]+)</td>', body)
    wanted = ["Station", "Mesh and gateway", "Time", "Display and power", "Firmware update", "Remote Admin",
              "IP network", "KISS", "Position", "APRS", "Telemetry", "Sensors", "Groups / messaging",
              "Store node", "Alarm / beeper", "Userbutton", "Blocked callsigns"]
    got = [t for t in titles if t in wanted]
    assert got == wanted, got
    for stale in ("Groups and messaging", "Alarm and beeper", "Blocked calls<", "Auto update", "(RM1)"):
        assert stale not in body, stale


def test_info_sensor_rows_follow_the_wx_order() -> None:
    body = _info_body()
    i = body.index('<tr><td>Sensors</td>')
    j = body.index("</td></tr>", i)
    labels = re.findall(r'(?:infoOnOff|infoText)\("([^"]+)"|web_client\.printf\("(Temp Offset)', body[i:j])
    flat = [a or b for a, b in labels]
    assert flat == ["AHT20", "Anemometer", "BME280", "BME680", "BMP280", "BMP390", "INA226", "INA226 transmit",
                    "LPS33", "MCU811", "SHT21", "UV (LTR390)", "1-Wire (DS18B20, DHT11, DHT22)",
                    "Swap indoor/outdoor temp", "Temp Offset", "Analog", "SoftSer"], flat


def test_info_max_voltage_is_printed_once_with_two_decimals() -> None:
    body = _info_body()
    assert body.count("node_maxv") == 1
    assert re.search(r'Max voltage: %\.2f V<br>", meshcom_settings\.node_maxv', body)


def test_info_symbol_is_escaped_and_none_when_unset() -> None:
    body = _info_body()
    i = body.index("Symbol table / symbol")
    blk = body[body.rindex("{", 0, i):body.index("}", i)]
    assert "htmlEscape" in blk and '"none"' in blk
    assert "%c" not in blk


def test_info_store_node_row_replaces_the_orphaned_notify_line() -> None:
    body = _info_body()
    i = body.index("<td>Store node</td>")
    assert body.index("<td>Groups / messaging</td>") < i < body.index("<td>Alarm / beeper</td>")
    row = body[i:body.index("</td></tr>", i)]
    for needle in ("msgstoreMode", "msgstoreListCsv", "msgstoreHoldHours", "msgstoreSlots", 'infoOnOff("Notify sender"'):
        assert needle in row, needle
    assert "ENABLE_MSGSTORE" in body[body.rindex("#if", 0, i):i]
    assert "sub_page_setup()'s" not in body


def test_info_auto_update_row_sits_in_the_firmware_update_section() -> None:
    body = _info_body()
    a = body.index('id=\\"au_tr\\"')
    assert body.index("<td>Mesh and gateway</td>") < a < body.index("<td>Remote Admin</td>")
    assert "Firmware update</td><td id=\\\"au_row\\\"" in body


def test_value_rows_show_only_with_a_delivering_sensor() -> None:
    """WEB-UI-02 Chrome checks: with no sensor (DK5EN-98) every value read 0.0; on DK5EN-1 (BME280 only) Tout,
    Gas and eCO2 read 0.0. Each value row is printed only when a sensor that delivers it is on."""
    body = _body()
    for label, cond in (("Temperature (I2C)", "if (wxTemp)"), ("Tout (1-Wire)", "if (bONEWIRE)"),
                        ("Humidity", "if (wxHum)"), ("Gas", "if (bBME680ON)"), ("eCO2", "if (bMCU811ON)")):
        row = body.index(f"<tr><td>{label}</td>")
        assert body.rindex(cond, 0, row) > body.rindex(";", 0, body.rindex(cond, 0, row)) - 200, label
        assert row - body.rindex(cond, 0, row) < 120, f"{label} row is not directly under {cond}"
    q = body.index("<tr><td>QFE</td>")
    assert q - body.rindex("if (wxPress)", 0, q) < 80

def test_info_hardware_row_keeps_the_webflash_contract() -> None:
    """WEB-UI-02 regression: merging Hardware into the Firmware row made tools/webflash.py read no
    hardware and refuse the OTA ('node reports None'). The row format is a machine contract."""
    body = _info_body()
    assert '<tr><td>Hardware</td><td>%s</td></tr>' in body
    webflash = (ROOT / "tools" / "webflash.py").read_text()
    assert 'Hardware</td><td>([A-Z0-9_+-]+)' in webflash


def test_info_position_uses_four_decimals() -> None:
    """WEB-UI-02 operator check on DK5EN-98: the info page printed lat/lon with 5 decimals; concept item 10 says 4."""
    body = _info_body()
    assert "Latitude / Longitude: %.4f / %.4f" in body
    assert "goes out as %.4f / %.4f" in body
    assert "%.5f" not in body


def test_setup_sensor_switches_are_alphabetical() -> None:
    """Operator 2026-12-12: BMP390 sat far below BMP280; the sensor switches are sorted A-Z."""
    t = (SRC / "web_functions" / "web_page_setup.cpp").read_text(errors="replace")
    i = t.index('setupCardOpen("Sensors"')
    j = t.index("#if defined(LPS33) || defined(ENABLE_BMP390)", i)   # the restart hint ends the sensor list
    labels = re.findall(r'_create_setup_switch_element\("[^"]+", "([^"]+)"', t[i:j])
    assert labels == ["AHT20", "Anemometer", "BME280", "BME680", "BMP280", "BMP390", "INA226", "INA226 transmit",
                      "LPS33", "MCU811", "SHT21", "UV (LTR390)"], labels


def test_mesh_card_follows_station_and_groups_live_on_the_messages_page() -> None:
    """Operator 2026-12-12: Mesh and gateway right after Station; the group settings sit on the Messages page."""
    setup = (SRC / "web_functions" / "web_page_setup.cpp").read_text(errors="replace")
    body = setup[setup.index("void sub_page_setup()"):]
    st, mesh, tm = (body.index(f'setupCardOpen("{t}"') for t in ("Station", "Mesh and gateway", "Time"))
    assert st < mesh < tm
    assert 'setupCardOpen("Groups / messaging"' not in body
    card = setup[setup.index("void webGroupsCard()"):setup.index("void sub_page_setup()")]
    for needle in ('setupCardOpen("Groups / messaging"', "setgrc", '"nomsgall"', '"nopmother"', "grp5').value),true)"):
        assert needle in card, needle
    web = (SRC / "web_functions" / "web_functions.cpp").read_text(errors="replace")
    msg = web[web.index("void sub_page_messages()"):]
    msg = msg[:msg.index("\n}\n")]
    assert "webGroupsCard();" in msg


def test_info_network_strings_are_escaped() -> None:
    body = _info_body()
    for needle in ("htmlEscape(String(meshcom_settings.node_ip))", "htmlEscape(String(meshcom_settings.node_dns))",
                   "htmlEscape(getEffectiveNtpServer())"):
        assert needle in body, needle


def test_position_and_temperature_cards_live_on_their_pages() -> None:
    """Operator 2026-12-12: position settings on the Position page, swap and temp offsets on the WX page."""
    setup = (SRC / "web_functions" / "web_page_setup.cpp").read_text(errors="replace")
    body = setup[setup.index("void sub_page_setup()"):]
    assert 'setupCardOpen("Position"' not in body and '"tempoffi"' not in body and '"tempswap"' not in body
    pos = setup[setup.index("void webPositionCard()"):setup.index("void webTempCard()")]
    for needle in ('setupCardOpen("Position"', '"latitude"', '"posprec"', '"track"'):
        assert needle in pos, needle
    tmp = setup[setup.index("void webTempCard()"):setup.index("void webGroupsCard()")]
    for needle in ('"tempswap"', '"tempoffi"', '"tempoffa"'):
        assert needle in tmp, needle
    web = (SRC / "web_functions" / "web_functions.cpp").read_text(errors="replace")
    pp = web[web.index("void sub_page_position()"):]
    assert "webPositionCard();" in pp[:pp.index("\n}\n")]
    assert "webTempCard();" in _body()
