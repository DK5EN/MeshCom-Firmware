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
              "IP network", "KISS", "Position frame", "Telemetry", "Sensors", "Groups / messaging",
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
    assert flat == ["AHT20", "Anemometer", "BME280", "BME680", "BMP280", "BMP390", "INA226",
                    "LPS33", "MCU811", "SHT21", "UV (LTR390)", "1-Wire (DS18B20, DHT11, DHT22)",
                    "Swap indoor/outdoor temp", "Temp Offset", "Analog", "Analog filter", "SoftSer"], flat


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
                        ("Humidity", "if (wxHum)"), ("Gas", "if (bBME680ON || sensExtAir(SENSQ_GAS, meshcom_settings.node_gas_res))"), ("eCO2", "if (bMCU811ON || sensExtAir(SENSQ_CO2, meshcom_settings.node_co2))")):
        row = body.index(f"<tr><td>{label}</td>")
        assert body.rindex(cond, 0, row) > body.rindex(";", 0, body.rindex(cond, 0, row)) - 200, label
        assert row - body.rindex(cond, 0, row) < 120, f"{label} row is not directly under {cond}"
    q = body.index("<tr><td>QFE</td>")
    assert q - body.rindex("if (wxPress)", 0, q) < 400   # ALT-QNH: the "waiting for the first reading" branch sits between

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
    j = t.index("#if defined(ENABLE_SOFTSER)", i)   # SoftSer (a console, not a sensor) follows the sensor list
    labels = re.findall(r'_create_setup_switch_element\("[^"]+", "([^"]+)"', t[i:j])
    assert labels == ["AHT20", "Anemometer", "BME280", "BME680", "BMP280", "BMP390", "INA226",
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
    assert 'setupCardOpen("Position' not in body and '"tempoffi"' not in body and '"tempswap"' not in body
    pos = setup[setup.index("void webPositionCard()"):setup.index("void webTempCard()")]
    for needle in ('setupCardOpen("Position frame and Sensor Data"', '"latitude"', '"posprec"', '"track"'):
        assert needle in pos, needle
    tmp = setup[setup.index("void webTempCard()"):setup.index("void webGroupsCard()")]
    for needle in ('"tempoffi"', '"tempoffa"'):
        assert needle in tmp, needle
    assert "tempswap" not in tmp, "POSFRAME-BUILDER D9: the swap select left the Temperature card"
    web = (SRC / "web_functions" / "web_functions.cpp").read_text(errors="replace")
    pp = web[web.index("void sub_page_position()"):]
    pp = pp[:pp.index("\n}\n")]
    assert "webPositionCard();" in pp
    assert pp.index("webPositionCard();") < pp.index("webTelemetryCard();"), "D15: Telemetry directly below the position card"
    assert "webTempCard();" in _body()


def test_moved_cards_sit_inside_content_inner() -> None:
    """Chrome check DK5EN-1 2026-12-12: the Position card was printed after the closing </div> of
    #content_inner, so it lost the page indent and the check buttons rendered as empty bars; mc.js
    mcEditing() also only looks inside #content_inner. The card call must come before that </div>."""
    web = (SRC / "web_functions" / "web_functions.cpp").read_text(errors="replace")
    for text, fn, card in ((web, "void sub_page_position()", "webPositionCard();"), ((SRC / "web_functions" / "web_page_wx.cpp").read_text(errors="replace"), "void sub_page_wx()", "webTempCard();")):
        body = text[text.index(fn):]
        body = body[:body.index("\n}\n")]
        c = body.index(card)
        assert '"</table></div>"' not in body[:c], f"{fn}: #content_inner closed before {card}"
        assert '"</div>"' in body[c:], f"{fn}: #content_inner not closed after {card}"


def test_temperature_card_names_sensors_and_has_no_swap_select() -> None:
    """Operator 2026-12-12: "swap indoor/outdoor" read as if the offsets swapped too. The offsets belong to the
    sensor (main: node_tempi_off, applied in bmx280/bme680/bmp390/aht20/DHT/LPS22; second: node_tempo_off, applied in
    onewire/sht21), so the card names each sensor. POSFRAME-BUILDER D9: the role select left the card for the
    position frame builder (setter posframe)."""
    setup = (SRC / "web_functions" / "web_page_setup.cpp").read_text(errors="replace")
    tmp = setup[setup.index("void webTempCard()"):setup.index("void webGroupsCard()")]
    assert "Swap indoor/outdoor" not in tmp and "Indoor Temp Offset" not in tmp
    assert "Main sensor (%s) is sent as:" not in tmp and 'id=\\"tempswap\\"' not in tmp and 'setupOption(' not in tmp
    assert "Offset main sensor (%s)" in tmp and "Offset second sensor (%s)" in tmp
    # the offset each label names must be the one the drivers add to that sensor
    i = tmp.index("Offset main sensor"); assert tmp.index("node_tempi_off", i) < tmp.index("Offset second sensor")
    for drv, off in (("bmx280.cpp", "node_tempi_off"), ("sht21.cpp", "node_tempo_off"), ("onewire_functions.cpp", "node_tempo_off")):
        assert off in (SRC / drv).read_text(errors="replace"), drv
    # TEMP-OFF-01: the DHT and the RAK's LPS22 take the main offset, so the label has to name them
    common = (SRC / "web_functions" / "web_page_common.h").read_text(errors="replace")
    main = common[common.index("String webTempMainName()"):common.index("String webTempSecondName()")]
    assert "bLPS33" in main and "dht_found" in main and '"DHT22"' in main


def test_qnh_is_computed_from_the_current_altitude() -> None:
    """ALT-QNH 2026-12-13: QNH comes from the shared qnhFromQfe() with nodeAltNow() (stored or settled GPS altitude),
    never from a base altitude latched once; unknown altitude -> 0 (no QNH), never QFE as QNH."""
    for p in ("esp32/esp32_main.cpp", "nrf52/nrf52_main.cpp"):
        assert "getPressASL(" not in (SRC / p).read_text(errors="replace"), p
    n = (SRC / "nrf52/nrf52_main.cpp").read_text(errors="replace")   # the LPS33 QNH site stays in the nRF52 loop
    assert "nodeAltNow()" in n[n.index("qnhFromQfe("):n.index("qnhFromQfe(") + 200]
    for p in ("sensor_refresh.cpp",):   # SENS-07: the BMx280 body of both mains moved into sensorReadBmxGroup()
        t = (SRC / p).read_text(errors="replace")
        i = t.index("qnhFromQfe(")
        assert "nodeAltNow()" in t[i:i + 200], p
        assert "node_press_asl = isfinite(qnh_bmx) ? qnh_bmx : 0.0f;" in t, p
        assert i < t.index("baroBaseEnsure();") < t.index("const int alt_bmx = getPressALT();") < t.index("node_press_alt = alt_bmx;"), p


def test_wx_page_has_no_sensor_role_row() -> None:
    """POSFRAME-BUILDER D9: "Main sensor sent as" left the WX page with the swap switch."""
    body = _body()
    assert "<tr><td>Temperature swap</td>" not in body and "Main sensor sent as" not in body
    assert "node_temp_swap" not in body


def test_restart_hint_sits_in_the_sensor_row() -> None:
    """Operator 2026-12-12: the BMP390 restart hint stood below UV (LTR390); it belongs to its own row."""
    t = (SRC / "web_functions" / "web_page_setup.cpp").read_text(errors="replace")
    assert "if the sensor is not found after switching it on, restart the node" not in t
    for sw in ('"bmp390", "BMP390", "enable BMP390 sensor; restart the node if it is not found after switching on"',
               '"lps33", "LPS33", "enable LPS33 pressure sensor; restart the node if it is not found after switching on"'):
        assert sw in t, sw


def test_switch_focus_keeps_the_switch_colours() -> None:
    """Operator 2026-12-12: a switch turned off stayed light red while focused (input:focus background), and the
    focus ring was cut at the card edge (open card clipped its content)."""
    css = (SRC / "web_functions" / "web" / "mc.css").read_text(errors="replace")
    assert "input:not([role=switch]):focus" in css and "select:focus,input:focus," not in css
    assert ".cardopen>div {overflow:visible;" in css


def test_battery_row_says_usb_when_the_charger_reports_no_battery() -> None:
    """T-Beam DK5EN-92 2026-12-12: the AXP2101 reports no battery while the ADC reads the 5 V rail; the Info page
    said "5.205V (100%), no battery" where the Heltec says "USB (no battery)"."""
    t = (SRC / "web_functions" / "web_page_info.cpp").read_text(errors="replace")
    i = t.index('"<tr><td>Battery</td><td>USB (no battery)"')
    blk = t[t.rindex("BAT-04", 0, i):i]
    assert "usbOnly = (global_batt == 0.0) || (bci.state == BCS_NO_BATT)" in blk
    assert "bci.state != BCS_NO_BATT) battChargeFormat" in blk


def test_web_pages_include_the_tbeam1w_header_they_use() -> None:
    """v4.41a.12.13 release build: the page split (7eee254d) left web_page_info.cpp and web_page_setup.cpp using
    tbeam1wCurrentCap / tbeam1wPowerText without including tbeam1w_pa_cap.h; only LilyGo_T-Beam-1W compiles that
    branch, and the host gate does not build it."""
    import re
    for p in sorted((SRC / "web_functions").glob("*.cpp")):
        t = p.read_text(errors="replace")
        if re.search(r"\btbeam1w[A-Z]\w*\s*\(", t):
            assert '#include "tbeam1w_pa_cap.h"' in t, p.name


# ---- POS-CFG-01 wave 5: the "Position frame" card owns the position-frame settings, one place per setting ----------------
def _pf_setup() -> str:
    return (SRC / "web_functions" / "web_page_setup.cpp").read_text(errors="replace")


def _pf_func(src: str, head: str) -> str:
    i = src.index(head)
    return src[i:src.index("\n}\n", i)]


def test_name_comment_symbol_moved_out_of_the_setup_page() -> None:
    body = _pf_func(_pf_setup(), "void sub_page_setup()")
    for gone in ('"setname"', '"atxt"', '"symid"', '"symcd"', '"inatx"', 'setupCardOpen("APRS",'):
        assert gone not in body, gone


def test_position_frame_card_has_the_settings() -> None:
    card = _pf_func(_pf_setup(), "void webPositionCard()")
    assert 'setupCardOpen("Position frame and Sensor Data", "What the position beacon carries: the mandatory parts and the values you choose, within the byte budget."' in card
    # the symbol is saved by the picker (mc.js sympPick: setvalue('symid'), then setvalue('symcd'))
    js = (SRC / "web_functions" / "web" / "mc.js").read_text()
    assert "setvalue('symid',t," in js and "setvalue('symcd',c," in js
    for needle in ('"setname"', '"atxt"', "webSymbolPickerButton(meshcom_settings.node_symid", '"latitude"', '"posprec"', '"pfcomment"', '"pfname"',
                   '"gps"', '"track"', 'buildOwnPositionPayload(true,', 'id=\\"pfcard\\"',
                   'data-sf=', 'data-bw=', 'data-cr=', 'data-pre=', 'data-ovh=',
                   "Comment and name count toward the frame budget in the builder below; shorten them when the frame is too long."):
        assert needle in card, needle
    # operator 2026-12-13: the old locked-row table above the inputs duplicated the builder and is gone
    setup = _pf_setup()
    assert "static void posFrameRow" not in setup and "static void posFrameTagRow" not in setup
    assert 'class=\\"pfrows\\"' not in card and ">fixed</span>" not in setup


def test_position_frame_card_has_the_builder_markup_of_the_contract() -> None:
    """POSFRAME-BUILDER 3a/3b contract: ids and data attributes mc.js (position builder) codes against."""
    card = _pf_func(_pf_setup(), "void webPositionCard()")
    for pid in ("poscard", "pospool", "posrows", "posptime", "posreset", "possave", "posprev", "posstat"):
        assert f'id=\\"{pid}\\"' in card, pid
    for attr in ("data-posvals", "data-inuse", "data-tswap", "data-postime", "data-budget", "data-atxt", "data-name", "data-left",
                 "data-grc", "data-b=", "data-bsrc", "data-a=", "data-asrc", "data-n=", "data-nsrc", "data-r=", "data-pos=", "data-possrc"):
        assert attr in card, attr
    for attr in ("data-kw=", "data-unit=", "data-now=", "data-max=", "data-src="):
        assert attr in card, attr
    assert 'data-off=' in card and "webPosValMax(" in card and "webPosValSource(" in card and "posValuesNow(" in card
    assert "posValsToKw(meshcom_settings.node_posvals" in card and "posValsInUse(meshcom_settings.node_posvals)" in card
    assert "posBudgetInputs(" in card and "posValsDroppedLast()" in card
    assert 'role=\\"status\\" aria-live=\\"polite\\"' in card and 'aria-label=\\"Save position frame settings\\"' in card
    assert '<label for=\\"posptime\\">Interval:</label>' in card
    for opt in ("900", "1200", "1800", "2700", "3600"):
        assert opt in card, opt
    assert "30 min (default)" in card and "custom (%i min)" in card
    assert 'id=\\"pfcard\\"' in card and card.index('id=\\"poscard\\"') < card.index('id=\\"pfcard\\"'), "the builder sits above the preview"


def test_position_frame_card_lost_the_three_switches_and_the_interval_field() -> None:
    """POSFRAME-BUILDER D10/D11: posparmk, uvtag, inatx are console only; the interval is the select."""
    s = _pf_setup()
    card = _pf_func(s, "void webPositionCard()")
    for gone in ('"posparmk"', '"uvtag"', '"inatx"', '"pfpostime"', '"postime"', "Position interval (s)", "off until the map server"):
        assert gone not in card, gone
    # the single setters stay for other clients
    w = (SRC / "web_functions" / "web_setup.cpp").read_text(errors="replace")
    for row in ('"uvtag"', '"posparmk"', '"inatx"', '"postime"', '"tempswap"'):
        assert row in w, row


def test_postime_is_a_web_setparam_through_the_console_with_the_floor() -> None:
    t = (SRC / "web_functions" / "web_setup.cpp").read_text(errors="replace")
    assert re.search(r'WSP_INT\s+\("postime", "postime", meshcom_settings\.node_postime\)', t)
    # a value the setter clamped (--postime 5 stores 300) is OK, the read-back echoes the stored one (web_int_clamp.h, host-tested)
    assert '#include "web_int_clamp.h"' in t
    assert re.search(r"case WS_T_INT:\s+return webIntMatches\(p\.name, \(int\)wsNum\(p\.var\), value\.c_str\(\)\);", t)
    assert "value.toInt()" not in _pf_func(t, "static bool wsMatches")


def test_position_frame_tags_are_read_from_the_offset_the_frame_builder_reports() -> None:
    # a '/' in the operator name ("Max/Berlin") must not be taken for a tag: the card parses only from PosTextFit::tagsAt
    setup = _pf_setup()
    assert "static int posFrameTag(" not in setup
    card = _pf_func(setup, "void webPositionCard()")
    assert "buildOwnPositionPayload(true, dropped, sizeof(dropped), &tagsAt)" in card
    # the mandatory tags of the builder rows are read from that offset too
    for letter in "BAN":
        assert f"webPosFrameTag(pf.c_str(), tagsAt, '{letter}'" in card, letter
    loop = (SRC / "loop_functions.cpp").read_text(errors="replace")
    fn = _pf_func(loop, "String PositionToAPRS(")
    assert "txtFit.tagsAt = (int)(strlen(msg_start) - strlen(strconcat))" in fn
    assert "*fitOut = txtFit;" in fn
    # POSFRAME-BUILDER W2a: the selected frame (node_posvals) goes through posBuilderAssemble into the same strconcat, so
    # tagsAt, the drop marker and fitOut stay one path; the legacy frame keeps posTagSet and its /V= key (POS-VKEY-01:
    # the server picks the APRS-IS telemetry set by it); the dead water-level buffers stay gone
    assert "posBuilderAssemble(strconcat, sizeof(strconcat)" in fn and "posTagSet(" in fn
    assert "cversion" in fn and "csfpegel" not in fn
    own = _pf_func(loop, "String buildOwnPositionPayload(")
    assert "int *tagsAt" in own and "*tagsAt = fit.tagsAt;" in own
    assert "int tagsAt;" in (SRC / "pos_text_budget.h").read_text(errors="replace")


def test_airtime_per_hour_counts_the_position_hops_and_says_at_least() -> None:
    card = _pf_func(_pf_setup(), "void webPositionCard()")
    assert 'data-hops=\\"%i\\"' in card and "meshcom_settings.max_hop_pos" in card   # the runtime value the Info page shows
    js = (SRC / "web_functions" / "web" / "mc.js").read_text(errors="replace")
    blk = js[js.index("// POSFRAME-JS-BEGIN"):js.index("// POSFRAME-JS-END")]
    assert "k=1+Math.max(+d.hops||0,0)" in blk and "at least '+h+' s per hour" in blk
    assert "(2 hops: up to 3 transmissions)" not in blk


def test_info_page_has_one_position_frame_section_with_the_ina226_transmit_row() -> None:
    body = _info_body()
    assert "<tr><td>Position</td>" not in body and "<tr><td>APRS</td>" not in body
    i = body.index("<tr><td>Position frame</td>")
    j = body.index("</td></tr>", i)
    sec = body[i:j]
    for needle in ("Operator Name", "APRS Comment", "Symbol table / symbol", 'infoOnOff("INA226 transmit"', "buildOwnPositionPayload(true,"):
        assert needle in sec, needle


# ---- operator 2026-12-13: Telemetry over LoRa and Weather to APRS-IS over Wi-Fi moved from Settings to the WX page ------
def _setup_cpp() -> str:
    return (SRC / "web_functions" / "web_page_setup.cpp").read_text(errors="replace")


def test_wx_page_calls_the_aprs_card_after_the_temperature_card_and_not_the_telemetry_card() -> None:
    body = _body()
    assert body.index("webTempCard();") < body.index("webAprsWxCard();")
    assert "webTelemetryCard();" not in body, "D15: the Telemetry card moved to the Position page"
    t = (SRC / "web_functions" / "web_page_wx.cpp").read_text(errors="replace")
    assert t.startswith("#if !defined(NRF52_SERIES) || HAS_NRF_ETH"), "the page stays RAK-with-Ethernet capable"
    assert 'web_page_cards.h' in t and "void webTelemetryCard();" in (SRC / "web_functions" / "web_page_cards.h").read_text()
    w = (SRC / "web_functions" / "web_functions.cpp").read_text(errors="replace")
    assert '#include "web_page_cards.h"' in w


def test_telemetry_card_has_its_new_name_and_hint_and_the_old_markup() -> None:
    s = _setup_cpp()
    i = s.index("void webTelemetryCard()")
    card = s[i:s.index("\n}\n", i)]
    assert 'setupCardOpen("Telemetry over LoRa"' in card and "Telemetry (APRS PARM / UNIT)" not in s
    assert "Sends the chosen sensor values as APRS telemetry over LoRa (group 100001)." in card
    assert "aprs.fi shows them as telemetry graphs. Values that also go out here are marked in the position frame builder above." in card
    for needle in ('id=\\"telcard\\"', 'id=\\"telpool\\"', 'id=\\"telrows\\"', 'id=\\"telptime\\"', 'id=\\"telsave\\"', 'id=\\"telprev\\"', "setupTelSensorBuilt(ki.sensor)", "setupTelSensorOn(ki.sensor)"):
        assert needle in card, needle
    assert "#if defined(ESP32)" not in card, "telemetry is on every board with a web GUI (RAK with Ethernet too)"


def test_aprswx_card_is_esp32_only_with_the_configurator_markup_and_the_telemetry_sensor_rules() -> None:
    s = _setup_cpp()
    i = s.index("void webAprsWxCard()")
    card = s[i:s.index("\n}\n", i)]
    assert card.split("{", 1)[1].lstrip().startswith("#if defined(ESP32)") and card.rstrip().endswith("#endif")
    assert 'setupCardOpen("Weather to APRS-IS over Wi-Fi"' in card
    order = [card.index(x) for x in ('"aprswx", "Weather reports"', 'id=\\"awx_missing\\"', 'id=\\"awxpool\\"', 'id=\\"awxrows\\"', 'id=\\"awxline\\"', '"aprswxint"', '"aprsispass"', "Send weather report now")]
    assert order == sorted(order), "layout top to bottom: switch, missing line, configurator, preview, fields, button"
    for kw in ("wind", "gust", "t:main", "t:second", "hum", "b:qnh", "b:station"):
        assert f'"{kw}"' in card, kw
    assert "setupTelSensorBuilt(c.sensor)" in card and "setupTelSensorOn(c.sensor)" in card, "same rules as the telemetry chips, no copy"
    assert "Never shown, only whether it is set." in card
    js = (SRC / "web_functions" / "web" / "mc.js").read_text(errors="replace")
    blk = js[js.index("// APRSWX-JS-BEGIN"):js.index("// APRSWX-JS-END")]
    for needle in ("setvalue('aprswxfields'", "Choose at least one of temperature, humidity, pressure.", "fetch('/aprswxpreview')", "Preview not available.", "Last attempt: "):
        assert needle in blk, needle
    assert "innerHTML" not in blk.replace("awxQ('awxrows').innerHTML=h", ""), "server strings only as textContent"


def test_aprswx_card_renders_the_stored_field_list_and_the_hint_sits_at_the_passcode() -> None:
    """Review 2026-12-13: MUST 1 the configurator starts from data-fields (node_aprswxfld), never from defaults;
    SHOULD 6 the passcode hint sits before the Send button, the send answer has its own status line."""
    s = _setup_cpp()
    i = s.index("void webAprsWxCard()")
    card = s[i:s.index("\n}\n", i)]
    assert 'id=\\"awxcard\\" data-fields=\\"%s\\"' in card and "htmlEscape(String(awxEff))" in card, "attribute-escaped list"
    # advisor round 2: the EFFECTIVE list (invalid stored value -> default, like the report builder), never raw NVS text
    assert "aprsWxFieldsToString(aprsWxFieldsMaskOrDefault(meshcom_settings.node_aprswxfld), awxEff" in card
    assert card.index('"aprsispass"') < card.index("Never shown, only whether it is set.") < card.index('id=\\"aprswx_send\\"')
    assert 'onclick=\\"awxSendNow()\\"' in card and 'id=\\"awx_sendst\\"' in card and card.index('id=\\"aprswx_send\\"') < card.index('id=\\"awx_sendst\\"')
    js = (SRC / "web_functions" / "web" / "mc.js").read_text(errors="replace")
    blk = js[js.index("// APRSWX-JS-BEGIN"):js.index("// APRSWX-JS-END")]
    assert "awxDEF" not in blk, "no default list in the script: an unknown list disables the save"
    assert "dataset.fields" in blk and "'/callfunction/?sendaprswx='" in blk



# ---- POSFRAME-BUILDER wave 3a: the "posframe" setter checks the budget before it stores anything --------------------------
def _posframe_handler() -> str:
    t = (SRC / "web_functions" / "web_setup.cpp").read_text(errors="replace")
    i = t.index('setupData->paramName.equals("posframe")')
    return t[i:t.index("\n    }\n", i)]


def test_posframe_setter_asks_the_pure_function_and_stores_only_after_its_success_branch() -> None:
    h = _posframe_handler()
    # the checks (fields, keywords, budget) are webPosFrameApply() in web_pos_frame.h, host-tested; no copy of them here
    assert "webPosFrameApply(" in h and "posBudgetInputs(" in h
    for gone in ("posValsParse(", "posBudgetCheck(", "posBudgetReason("):
        assert gone not in h, f"{gone} lives in webPosFrameApply() now"
    ok = h.index("if(webPosFrameApply(")
    els = h.index("} else {", ok)
    success, refusal = h[ok:els], h[els:h.index("char pfKwOut[")]
    for store in ("node_posvals", "node_temp_swap", "node_postime"):
        assert f"meshcom_settings.{store} =" in success or f"memcpy(meshcom_settings.{store}" in success, store
        assert f"meshcom_settings.{store}" not in refusal, f"{store} is not touched on a refusal"
    assert success.count("save_settings();") == 1 and "save_settings" not in refusal
    assert "WS_RETURNCODE_FAIL" in refusal and "setupData->why" in refusal and "WS_RETURNCODE_OKAY" in success
    # nothing is stored before the call (the handler up to it only reads)
    assert not re.search(r"meshcom_settings\.\w+\s*=[^=]", h[:ok]) and "memcpy(meshcom_settings" not in h[:ok] and "save_settings" not in h[:ok]
    t = (SRC / "web_functions" / "web_setup.cpp").read_text(errors="replace")
    assert '#include "web_pos_frame.h"' in t


def test_position_builder_markup_reworked_after_the_review() -> None:
    card = _pf_func(_pf_setup(), "void webPositionCard()")
    # MUST 2: the groups tag is counted without a position (bytes from posBudgetInputs), independent of the frame
    assert 'data-grc=\\"%u\\"' in card and "(unsigned)pbG" in card
    # MUST 3: the classic list is what the dry frame sends, the swap is mapped back by the host-tested helper
    assert "webPosClassicLetters(pf.c_str(), tagsAt, meshcom_settings.node_temp_swap != 0" in card
    assert "!now[i].present" not in card.split("// the classic frame")[1].split("char left[")[0], "no list by 'has a reading'"
    # SHOULD 4/5: altitude with metres, absent reasons
    assert "nodeAltNow()" in card and "altKnown(altNow)" in card and '"%i m, %s"' in card
    for reason in ("no position yet", "not sent now: telemetry is on", "no battery reading on this board (USB)", '"not set"'):
        assert reason in _pf_setup(), reason
    # SHOULD 6: nothing dropped -> data-left is "" (posValsToKw("") would say "off")
    assert "left[0] = '\\0';" in card and "if (posValsDroppedLast()[0] != '\\0')" in card
    # SHOULD 8: no chip for a sensor the build lacks; "no reading now" is data-off of a built one
    # ... unless the stored selection holds it (set on the console): then its chip stays so the browser budget counts it
    assert "if (!setupTelSensorBuilt(setupPosValSensor(d->letter)) &&" in card and "strchr(meshcom_settings.node_posvals, d->letter)" in card
    assert "now[i].present ? \"\" : \" data-off=" in card
    # SHOULD 9/10: the hint at Save, ids the preview script writes to
    assert "Save comment and name first; they count with their saved value." in card
    for pid in ("pfpre", "pfcap", "pfbytes", "pfair"):
        assert f'id=\\"{pid}\\"' in card, pid
    # nits
    assert 'id=\\"posreset\\" aria-label=\\"Reset position frame builder\\"' in card


def test_position_builder_script_reworked_after_the_review() -> None:
    js = (SRC / "web_functions" / "web" / "mc.js").read_text(errors="replace")
    blk = js[js.index("// POSB-JS-BEGIN"):js.index("// POSB-JS-END")]
    for needle in ("function posbModel(", "Classic frame: save this frame to choose its values yourself.",
                   "not sent now: telemetry is on (sent once you save this frame)", "Preview with your unsaved changes",
                   "(no reading now)", "dataset.pb0", "+d.grc||0", "posFrameInit(len,+telQ('posptime').value)",
                   "Save comment and name first; they count with their saved value."):
        assert needle in blk, needle
    assert "now+=0" not in blk and "Classic frame: save to choose" not in blk and "(sensor off)" not in blk
    # the refusal reason of the node reaches #posstat through setvalue()'s callback, one air time code for both frames
    assert "function setvalue(param,value,refresh,done" in js and "setvalue('posframe'" in blk
    assert "function posFrameInit(pl,iv)" in js and js.count("function posToA(") == 1
    cards = (SRC / "web_functions" / "web_page_cards.h").read_text()
    assert "Cards of the WX page" not in cards


def test_symbol_picker_on_every_board_with_the_small_sprite() -> None:
    setup = _pf_setup()
    i = setup.index("    // SYMPICK: picker button")
    blk = setup[i : setup.index("\n\n", i) if "\n\n" in setup[i:] else i + 600]
    # all boards (operator 2026-12-13, about 8 KB): the picker button, no text fields, no board guard
    assert "webSymbolPickerButton(meshcom_settings.node_symid, meshcom_settings.node_symcd)" in blk
    assert "WEB_SYMPICK" not in setup and "pfsymtab" not in setup and "pfsymcode" not in setup
    web = (SRC / "web_functions" / "web_functions.cpp").read_text(errors="replace")
    assert "WEB_SYMPICK" not in web
    k = web.index("void webSymbolPickerButton(")
    fn = web[k : web.index("\n}\n", k)]
    for needle in ('id=\\"symbtn\\"', 'onclick=\\"sympOpen()\\"', "data-t=", "data-c=", "data-s=", "WEB_APRS_SYM_TOP_TAG", "WEB_SYM_TOP", "aria-label=\\\"APRS symbol: table"):
        assert needle in fn, needle
    # a symbol outside the 32 tiles gets no tile span, only the code (the JS adds the name)
    assert "if (idx >= 0)" in fn and "(idx % 8) * 24" in fn and "(idx / 8) * 24" in fn
    # the PNG is raw (no Content-Encoding), image/png, long cache, every board
    asset = web[web.index("static bool deliver_web_asset") : web.index("void work_webpage(void)")]
    assert "GET /aprs-sym-top.png" in asset and "GET /aprs-sym-0.png" not in asset
    assert 'type = "image/png"' in asset and "raw ? NULL" in asset
    gen = (ROOT / "src" / "web_functions" / "web_assets.h").read_text()
    k = gen.index("#define WEB_APRS_SYM_TOP_TAG")
    assert "#if" not in gen[k - 120 : k] and "0x89,0x50,0x4e,0x47" in gen[k : k + 400]
    js = (SRC / "web_functions" / "web" / "mc.js").read_text()
    assert "Symbols: aprs-symbols by Heikki Hannikainen OH7LZB and contributors (github.com/hessu/aprs-symbols), CC BY-SA 2.0." in js
    assert "aprs-symbol-index (github.com/hessu/aprs-symbol-index), CC BY-SA 4.0." in js


def test_position_table_has_no_rows_the_card_below_already_shows() -> None:
    # operator 2026-12-13: Latitude, Longitude, Altitude and Symbol are fields of the Position frame card below
    web = (SRC / "web_functions" / "web_functions.cpp").read_text(errors="replace")
    page = _pf_func(web, "void sub_page_position()")
    for row in ("<td>Latitude</td>", "<td>Longitude</td>", "<td>Altitude</td>", "<td>Symbol</td>"):
        assert row not in page, row
    for row in ("<td>Satellites</td>", "<td>Next</td>", "Send Position"):
        assert row in page, row
