"""The setup page lays its elements out in CSS grids: `grid3` rows are label + input + button
(`_create_setup_textinput_element`), `grid2` rows are
label + switch (`_create_setup_switch_element`). An element in the wrong grid shifts every
later cell (2026-12-11: the beeper switches inside the grid3 block put the buttons left and
the inputs right in "External Hardware Settings")."""

import os
import re
from pathlib import Path

ROOT = Path(os.environ.get("MC_TEST_ROOT", Path(__file__).resolve().parents[2]))
SRC = ROOT / "src" / "web_functions" / "web_page_setup.cpp"  # WEB-UI-02: sub_page_setup() moved here

CELLS = {
    "_create_setup_textinput_element": 3,
    "_create_setup_switch_element": 2,
}
CALL = re.compile(r"^\s*(" + "|".join(CELLS) + r")\(\s*\"([^\"]*)\"")
GRID = re.compile(r'class=\\"grid grid([23])\\"')
HELPER = re.compile(r'^\s*setup(?:CardOpen|Grid)\(.*"grid([23])"\);')   # WEB-UI-02 helpers: header / next grid
CLOSE = re.compile(r'^\s*setupCardClose\(\);')


def misplaced() -> list[str]:
    bad: list[str] = []
    grid: int | None = None
    for n, line in enumerate(SRC.read_text(encoding="utf-8").splitlines(), 1):
        if "web_client.print" in line:
            m = GRID.search(line)
            if m:
                grid = int(m.group(1))
            elif "</div>" in line:
                grid = None
        h = HELPER.match(line)
        if h:
            grid = int(h.group(1))
        elif CLOSE.match(line):
            grid = None
        c = CALL.match(line)
        if c and grid is not None and CELLS[c.group(1)] != grid:
            bad.append(f"web_page_setup.cpp:{n} {c.group(2)} ({CELLS[c.group(1)]} cells) in grid{grid}")
    return bad


def test_every_setup_element_sits_in_a_grid_with_its_cell_count() -> None:
    assert misplaced() == []


# ---- WEB-UI-02 wave 2 (UI lens): accessible names, via row, KISS auth, labels, CSS -------------------------------------
WF = ROOT / "src" / "web_functions" / "web_functions.cpp"
CSS = ROOT / "src" / "web_functions" / "web" / "mc.css"


def _setup() -> str:
    return SRC.read_text(encoding="utf-8")


def test_every_card_toggle_has_an_accessible_name_and_state() -> None:
    src = _setup()
    toggles = re.findall(r'class=\\"cardtoggle\\"[^\n]*', src)
    assert len(toggles) >= 3  # setupCardOpen, External Interfaces, Web login password
    for t in toggles:
        assert 'aria-label=\\"Open/close ' in t and "aria-expanded=" in t, t
    assert 'aria-expanded=\\"%s\\"' in src and 'open ? "true" : "false"' in src  # only the open card renders "true"
    assert src.count('aria-expanded=\\"false\\"') == 2  # the two literal cards are closed


def test_check_mark_buttons_are_named() -> None:
    src = _setup()
    wf = WF.read_text(encoding="utf-8")
    assert 'aria-label=\\"Save %s\\"' in wf  # _setup_check_caption, used by every text input and select
    # no bare check-mark icon left in the setup page except the telemetry button, which names itself on the button
    bare = [l for l in src.splitlines() if 'btncheckmark\\"></i>' in l and "aria-label" not in l]
    assert bare == [], bare
    assert src.count("_setup_check_caption(") >= 3  # select button, position input, via row
    assert 'aria-label=\\"Reboot into OTA Updater\\"' in src
    assert 'aria-label=\\"Save groups\\"' in src


def test_via_call_is_dimmed_never_disabled() -> None:
    src = _setup()
    row = src[src.index('id=\\"viacall\\"'):][:400].split("//")[0]   # the markup, not the comment after it
    assert "disabled" not in row.replace('aria-disabled', "")
    assert 'class=\\"dim\\" aria-disabled=\\"true\\"' in row and "bVIA" in row


def test_kiss_auth_needs_a_password_and_shows_the_hint() -> None:
    src = _setup()
    assert "meshcom_settings.node_passwd[0] != 0x00 && meshcom_settings.node_passwd[0] != ' '" in src
    assert 'bKISSAUTH, nullptr, false, !bKISS || !pwSet)' in src
    assert "(node password from External Interfaces)" in src and "uses --passwd" not in src
    assert 'id=\\"kissauth_pw\\" class=\\"hint\\"%s>' in src and 'pwSet ? " hidden" : ""' in src


def test_labels_and_card_titles() -> None:
    src = _setup()
    assert "Listen to Group" not in src and "Group %i:" in src
    titles = re.findall(r'setupCardOpen\("([^"]*)"', src)
    assert titles and not [t for t in titles if "Settings" in t], titles
    assert {"IP network", "Position frame and Sensor Data", "Firmware update", "Manual command"} <= set(titles)
    assert "nodeSignedLat(" in src and "nodeSignedLon(" in src
    assert "max 49 bytes per list; sent every interval once all three are set" in src
    assert "2 decimals; Set stores" not in src   # operator 2026-12-12: hint removed
    assert 'label for=\\"manualcommand\\"' in src and 'id=\\"cfgfile\\" aria-label=' in src


def test_css_disabled_focus_collapsed_and_colours() -> None:
    css = CSS.read_text(encoding="utf-8")
    assert re.search(r"input:disabled,select:disabled,button:disabled\s*\{[^}]*border-style:dashed[^}]*cursor:not-allowed", css)
    assert re.search(r"input\[role=switch\]:disabled\s*\{[^}]*background-color:var\(--mcempty\)", css)
    assert re.search(r"\.dim\s*\{opacity:\.55", css)
    assert "outline:none" not in css and "disjplay" not in css
    assert re.search(r"input:focus-visible,select:focus-visible,button:focus-visible,textarea:focus-visible\s*\{outline:2px solid var\(--mcred\)", css)
    assert re.search(r"\.collapsablecard>div\s*\{[^}]*visibility:hidden", css) and re.search(r"\.cardopen>div\s*\{[^}]*visibility:visible", css)
    assert "visibility .0s .50s" in css  # the close animation runs before the card is hidden
    for bad in ("#E07B39", "#F0883E", "#8A5A00", "#D29922", "#4A3D12", "#FF3D00"):  # orange / brown
        assert bad.lower() not in css.lower(), bad
    assert "--fs-l:" not in css
    assert re.search(r"\.telrow button\s*\{min-width:2\.2em;min-height:2\.2em", css)
    assert css.count("@media (max-width:600px)") == 1
    assert css.index(".dim {") < css.index("/* Remote page")


def test_via_row_matches_the_check_column_and_labels() -> None:
    """WEB-UI-02 Chrome check: the via check button was 42 px next to 50 px buttons; label case."""
    css = (ROOT / "src" / "web_functions" / "web" / "mc.css").read_text(encoding="utf-8")
    assert "#content_inner .mcsegrow .mcsegval>button {min-width:50px;" in css
    src = _setup()
    assert '<label for=\\"via\\">Via:</label>' in src
    assert '"maxv", "Max batt. voltage",' in src
    assert "Pins: see page Pins." not in src


def test_narrow_screen_grid_cells_shrink() -> None:
    """WEB-UI-02 Chrome check at 380 px: #aumode and the config file input overflowed their card."""
    css = (ROOT / "src" / "web_functions" / "web" / "mc.css").read_text(encoding="utf-8")
    narrow = next(line for line in css.splitlines() if line.startswith("@media screen and (max-width:600px)"))
    for rule in (".grid>* {min-width:0;}", ".grid2 {grid-template-columns:minmax(0,550px)", "#content_inner select {max-width:55vw;}", "input[type=file] {max-width:100%;"):
        assert rule in narrow, rule


def test_mtu_sits_in_the_ip_network_card() -> None:
    """Operator 2026-12-12: the MTU select belongs to IP network, not to Mesh and gateway."""
    src = _setup()
    ip, kiss = src.index('setupCardOpen("IP network"'), src.index('setupCardOpen("KISS"')
    assert ip < src.index('id=\\"mtu\\"') < kiss
    info = (ROOT / "src" / "web_functions" / "web_page_info.cpp").read_text(encoding="utf-8")
    assert info.index('<tr><td>IP network</td>') < info.index('"MTU: %i (MSS %i)<br>"') < info.index("// ---- KISS")


def test_userbutton_card_says_what_the_button_does() -> None:
    """Operator 2026-12-12: 'enable user-button' did not explain the button. The hint names every gesture
    handled in src/onebutton_functions.cpp and the board-specific long press."""
    src = _setup()
    i = src.index('setupCardOpen("Userbutton"')
    card = src[i:src.index("setupCardClose()", i)]
    for gesture in ("Click: next display page", "Double click: display off / on", "Triple click: track", "Long press: %s"):
        assert gesture in card, gesture
    assert 'btnLong = "deep sleep' in card and "BOARD_HELTEC_V3" in card
    ob = (ROOT / "src" / "onebutton_functions.cpp").read_text(encoding="utf-8")
    for handler in ("btn.attachClick(singleClick)", "btn.attachDoubleClick(doubleClick)", "btn.attachMultiClick(tripleClick)", "btn.attachLongPressStart(PressLong)"):
        assert handler in ob, handler


def test_only_own_dms_names_the_outputs_not_an_app() -> None:
    """Operator 2026-12-12: the switch text names the firmware outputs (ext. UDP, KISS), not McApp."""
    src = (ROOT / "src" / "web_functions" / "web_page_setup.cpp").read_text(encoding="utf-8")
    assert '"foreign DMs reach no output: ext. UDP, KISS"' in src
    assert "McApp" not in src


def test_operator_review_labels_and_ip_order() -> None:
    """Operator review 2026-12-12 (DK5EN-1): label wording, ext. UDP IP under NTP (same field width as the
    other addresses), firmware selects in the field column (focus ring was clipped at the card edge)."""
    s = SRC.read_text(encoding="utf-8")
    assert '"LoRa TX power"' in s and '"TX power")' not in s and '>LoRa TX power:</label>' in s
    assert '"Gateway", "HamNet/Internet gateway"' in s
    assert '"Max batt. voltage"' in s and "2 decimals; Set stores" not in s
    assert ">RM1 LoRa remote management</label>" in s and "Enable remote management" not in s
    assert '"extudp", "Enable external UDP", ""' in s
    ntp, ext, mtu = s.index('"ownntp"'), s.index('"extudpip"'), s.index('<label for=\\"mtu\\">')
    assert ntp < ext < mtu and s.count("setupGrid(", ntp, ext) == 0
    fw = s[s.index('setupCardOpen("Firmware update"'):]
    assert fw.startswith('setupCardOpen("Firmware update", "Open this for the firmware update settings.", false, "grid3")')
    assert "grid-column:2/-1" not in fw[:fw.index("setupCardClose")]
    web = (ROOT / "src" / "web_functions" / "web_functions.cpp").read_text(encoding="utf-8")
    sw = web[web.index("void _create_setup_switch_element("):]
    assert "descriptionText[0]" in sw[:sw.index("\n}\n")], "empty description must not print ()"


def test_position_page_and_mtu_without_redundancy() -> None:
    """Operator 2026-12-12: GPS/Track rows repeated the card's switches, "(now x)" repeated the placeholder and the
    table, the long hint explained that; the MSS readout next to the MTU select was not wanted."""
    s = SRC.read_text(encoding="utf-8")
    assert "(now %s)" not in s and "start empty: only a value you type is sent" not in s
    # operator 2026-12-13: the field shows the altitude in use (GPS with a fix), like latitude and longitude
    assert '<p class=\\"hint\\">Altitude in use: from GPS while it has a fix, else the stored one. The check mark stores the value in the field; -1 clears it.</p>' in s
    assert 'setupAltInput()' in s and "nodeAltNow()" in s[s.index("static void setupAltInput()"):]
    assert "mtu_mss" not in s and "MSS %i" not in s
    web = (ROOT / "src" / "web_functions" / "web_functions.cpp").read_text(encoding="utf-8")
    pos = web[web.index("void sub_page_position()"):]
    pos = pos[:pos.index("\n}\n")]
    assert "<tr><td>GPS</td>" not in pos and "<tr><td>Track</td>" not in pos


# ---- operator 2026-12-12: APRS-IS weather card on Settings, analog input on the Pins page --------------------------------
SETUP = ROOT / "src" / "web_functions" / "web_setup.cpp"
PINS = ROOT / "src" / "web_functions" / "web_page_pins.cpp"
INFO = ROOT / "src" / "web_functions" / "web_page_info.cpp"
NODEFN = ROOT / "src" / "web_functions" / "web_nodefunctioncalls.cpp"


def _func(src: str, head: str) -> str:
    i = src.index(head)
    return src[i:src.index("\n}\n", i)]


def test_aprs_is_weather_card_follows_the_aprs_card_with_labelled_fields() -> None:
    """Operator 2026-12-13: both cards moved from Settings to the WX page (webTelemetryCard, webAprsWxCard)."""
    s = _setup()
    setup = _func(s, "void sub_page_setup()")
    assert 'setupCardOpen("APRS-IS weather"' not in setup and 'setupCardOpen("Telemetry' not in setup and 'id=\\"telcard\\"' not in setup, "no weather or telemetry card on Settings"
    wx = (ROOT / "src" / "web_functions" / "web_page_wx.cpp").read_text(encoding="utf-8")
    assert wx.index("webTempCard();") < wx.index("webAprsWxCard();") and "webTelemetryCard();" not in wx, "Telemetry moved to the Position page (POSFRAME-BUILDER D15)"
    b = s.index("void webAprsWxCard()")
    card = s[b:s.index("setupCardClose();", b)]
    assert s.index("void webTelemetryCard()") < b
    assert 'setupCardOpen("Weather to APRS-IS over Wi-Fi"' in card and "#if defined(ESP32)" in card
    for pid in ("aprswx", "aprswxint", "aprswxcall", "aprsisserver", "aprsisport", "aprsispass"):
        assert f'"{pid}"' in card, pid
    assert '_create_setup_textinput_element("aprsispass", "Passcode", "", meshcom_settings.node_aprsispass[0] ? "set" : "not set"' in card
    assert 'true, false);' in card.split('"aprsispass"')[2].split("\n")[0], "passcode input is type=password"
    assert 'onclick=\\"awxSendNow()\\"' in card and "Send weather report now" in card, "the button reads the callfunction answer (why) in awxSendNow()"
    assert "callfunction('sendaprswx'" not in card, "callfunction() throws the answer away"
    assert 'for=\\"aprswx_send\\"' in card, "the button has a label (BITV)"
    assert "differs from the node call" in card
    assert "node_aprsispass)" not in card.replace("node_aprsispass[0]", ""), "the passcode value is never printed"


def test_aprs_is_weather_setparams_go_through_the_console_and_the_passcode_is_write_only() -> None:
    w = SETUP.read_text(encoding="utf-8")
    for row in ('WSP_ONOFF ("aprswx", "aprswx"', 'WSP_INT   ("aprswxint", "aprswxint"',
                'WSP_STR   ("aprsisserver", "aprsis server"', 'WSP_INT   ("aprsisport", "aprsis port"'):
        assert row in w, row
    assert '"--aprswxcall %s"' in w and '"--aprsis pass %s"' in w
    get = w[w.index("void webSetup_getParam"):]
    assert 'equals("aprsispass")' in get
    blk = get[get.index('equals("aprsispass")'):][:260]
    assert '"set" : "not set"' in blk and "node_aprsispass," not in blk and "String(meshcom_settings.node_aprsispass" not in blk
    setp = w[w.index("void webSetup_setParam"):w.index("void webSetup_getParam")]
    ret = setp[setp.index('paramName.equals("aprsispass")) {'):][:700]
    assert '"set" : "not set"' in ret and "returnValue = meshcom_settings.node_aprsispass;" not in ret
    assert '"sendaprswx"' in NODEFN.read_text(encoding="utf-8") and '"--sendaprswx"' in NODEFN.read_text(encoding="utf-8")
    # APRSWX-NOW-01: with the reports off the button must get a reason, not "ok"
    assert "aprsWxSendRefuseWhy(bAPRSWX, aprsWxRefuseNow())" in NODEFN.read_text(encoding="utf-8")


def test_info_page_shows_the_aprs_is_weather_state_without_the_passcode() -> None:
    i = INFO.read_text(encoding="utf-8")
    blk = i[i.index("<tr><td>APRS-IS weather</td>"):][:900]
    for needle in ('infoOnOff("Weather reports"', "Report interval:", 'infoText("WX call"', "Server: %s:%i", '"set" : "not set"'):
        assert needle in blk, needle
    assert "node_aprsispass," not in blk


def test_analog_controls_moved_from_the_setup_page_to_the_pins_page() -> None:
    s = _setup()
    setup = _func(s, "void sub_page_setup()")
    for pid in ('"analogcheck"', '"afactor"', '"aslope"', '"aoffset"'):
        assert pid not in setup, f"{pid} still on the setup page"
    card = _func(s, "void webAnalogCard()")
    for pid in ('"analogcheck"', '"afilter"', '"afactor"', '"aslope"', '"aoffset"', '"aatten"', '"aalpha"'):
        assert pid in card, pid
    assert "#if defined(ANALOG_PIN)" in card and "This board has no analog input pin." in card
    assert 'id=\\"pn_analog\\"' in card and "<th scope=\\\"col\\\">" in card
    h = (ROOT / "src" / "web_functions" / "web_functions.h").read_text(encoding="utf-8")
    assert "void webAnalogCard();" in h
    pins = _func(PINS.read_text(encoding="utf-8"), "void sub_page_pins()")
    assert pins.index("webAnalogCard();") < pins.rindex('web_client.println("</div>");'), "inside #content_inner"
    w = SETUP.read_text(encoding="utf-8")
    for row in ('WSP_FLOAT ("aatten", "analog atten"', 'WSP_FLOAT ("aalpha", "analog alpha"', 'WSP_ONOFF ("afilter", "analog filter"'):
        assert row in w, row


def test_send_weather_button_sits_in_the_field_column() -> None:
    """Chrome check DK5EN-1 2026-12-12: in a grid2 the button took the 50 px check column and wrapped onto four
    lines. It belongs to the field column of the card's grid3, with an empty check cell."""
    s = SRC.read_text(encoding="utf-8")
    i = s.index('id=\\"aprswx_send\\"')
    assert 'setupGrid("grid2")' not in s[s.rindex('"aprsispass"', 0, i):i]
    assert '<div class=\\"grid grid3\\">' in s[s.rindex('setupCardOpen("Weather to APRS-IS over Wi-Fi"', 0, i):i]
    assert s[i:s.index("\n", i)].endswith('Send weather report now</button><span></span>");')


def test_external_interfaces_card_replaces_remote_admin() -> None:
    """WebUI concept A.1-A.5: one card for the node password and the interfaces it protects (board guards kept),
    App Link / Net Console left IP network, KISS/TCP left the KISS card, RM strict has no web switch."""
    s = SRC.read_text(encoding="utf-8")
    assert "Remote Admin" not in s.replace("(node password from External Interfaces)", "")
    ei = s.index("External Interfaces</label>")
    ipn = s.index('setupCardOpen("IP network"')
    card = s[ei:ipn]
    assert card.index("applink") < card.index("netconsole") < card.index('"kiss"') < card.index('for=\\"ra_on\\"')
    assert '#if defined(HAS_APPLINK)\n    _create_setup_switch_element("applink", "App Link", "app over LAN, port 8002; RAK: not together with ext UDP"' in card
    assert '#if !defined(BOARD_RAK4630) && !defined(DISABLE_NET_CONSOLE)\n    _create_setup_switch_element("netconsole", "Net Console", "port 2323, HMAC auth"' in card
    assert '#if defined(ESP32) && !defined(DISABLE_KISS_TCP)\n    _create_setup_switch_element("kiss", "KISS/TCP", "port 8001; TX, RxMeta and Auth in the KISS card"' in card
    assert "Open this for the node password and the interfaces it protects." in s
    assert 'id=\\"ra_st\\"' not in s and 'id=\\"wp_st\\"' not in s and "WP_ST_" not in s
    assert s.count('class=\\"btncheckmark\\" role=\\"img\\" aria-label=\\"Set the') == 2
    ip = s[ipn:s.index('setupCardOpen("KISS"')]
    assert "applink" not in ip and "netconsole" not in ip and "Open this for WiFi, addresses, MTU and ext UDP." in s
    kiss = s[s.index('setupCardOpen("KISS"'):]
    assert '_create_setup_switch_element("kiss"' not in kiss and "KISS/TCP is switched on in External Interfaces." in kiss
    assert '"rmstrict"' not in s
    assert "This is the login of this web page. It is not the node password of External Interfaces above." in s


def test_card_hints_sit_inside_the_grid() -> None:
    # .collapsablecard>div collapses only child divs: a <p class="hint"> printed between the card div and its grid stays
    # visible under a closed card (advisor, campaign WEBUI-EXT wave 3).
    s = _setup()
    for marker in ("This sets the password used to access App Link", "This is the login of this web page."):
        hint = s.index(marker)
        card = s.rindex("collapsablecard", 0, hint)
        grid = s.index('<div class=\\"grid grid3\\">', card)
        assert grid < hint, marker


def test_message_wake_is_shown_as_keep_display_off() -> None:
    """Operator 2026-12-13: the switch reads "Keep display off"; on = --msgwake off (a message does not light the display)."""
    s = SRC.read_text(encoding="utf-8")
    assert '"Message wake"' not in s
    assert "Keep display off" in s and "an incoming message does not turn an off display on" in s
    assert "setvalue('msgwake',this.checked?'off':'on',false)" in s
    assert "bMsgWake ? \"\" : \"checked\"" in s
