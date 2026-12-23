"""The defects an independent review found in the LOG-FORMAT-01 readers, and the contract for the
firmware that goes with them (docs/log-format.md)."""

from __future__ import annotations

import contextlib
import io
import json
import re
import shutil
import subprocess
import sys
import threading
import time
import types
from collections import Counter
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
TOOLS = ROOT / "tools"
for path in (ROOT, TOOLS, TOOLS / "bench"):
    sys.path.insert(0, str(path))

import meshlog_input  # noqa: E402

from tools.meshlog import classic_lines, convert, format_line, parse_line, read_log  # noqa: E402
from tools.meshlog.__main__ import main  # noqa: E402
from tools.meshlog.reader import EVENTS  # noqa: E402
from tools.meshlog.writer import convert_lines  # noqa: E402

FORMAT_DOC = (ROOT / "docs" / "log-format.md").read_text(encoding="utf-8")
#: everything str.splitlines() splits at
BREAKS = "\n\r\x0b\x0c\x1c\x1d\x1e\x85\u2028\u2029"
PACKET = {"via": "log", "len": 60, "type": ":", "msg": "E9F11105", "hop": "02", "srv": 0}
PACKET |= {"track": 0, "mesh": "00", "src": "DK5EN-91", "dst": "9999", "hw": 3, "mod": "3/8"}
TAIL = {"rssi": -90, "snr": 5, "dupflag": "n", "own": "-"}


def _block(language: str) -> str:
    return re.findall(rf"^```{language}\n(.*?)^```$", FORMAT_DOC, re.M | re.S)[0]


def _doc_python() -> dict:
    space: dict = {}
    exec(compile(_block("python"), "log-format.md", "exec"), space)
    return space


def _node(code: str, lines: list[str]) -> object:
    driver = "const rows = JSON.parse(require('fs').readFileSync(0, 'utf8'));\n"
    run = subprocess.run(
        ["node", "-e", _block("js") + driver + code],
        input=json.dumps(lines),
        capture_output=True,
        text=True,
        check=True,
        timeout=60,
    )
    return json.loads(run.stdout)


needs_node = pytest.mark.skipif(shutil.which("node") is None, reason="node is not installed")


def _old(line: str) -> list[str]:
    return list(classic_lines([line]))


# ---------------------------------------------------------------- one new line, one old line


@pytest.mark.parametrize("break_", BREAKS, ids=[f"U+{ord(c):04X}" for c in BREAKS])
def test_a_translated_line_never_holds_a_line_end(break_: str) -> None:
    forged = f"hi{break_}~1 99.000 8 W sys.reset why=forged"
    lines = [
        format_line("rx.pkt", {**PACKET, **TAIL, "text": forged}, 12.5, 7),
        format_line("nbr.rec", {"kind": "RPTTX", "up": 3, "len": 5, "text": forged}, 12.5, 8),
        format_line("tx.debug", {"what": "aprs_text", "text": forged}, 12.5, 9),
    ]
    # what a node that does not escape would send: the raw character inside the quotes
    if break_ not in "\r\n":
        lines.append(f'~1 12.500 10 I tx.debug what=aprs_text text="hi{break_}there"')
    for line in lines:
        assert len(line.splitlines()) == 1 or break_ in line, line
        [old] = _old(line + "\n")
        assert old.splitlines() == [old[:-1]] and old.endswith("\n"), ascii(old)
        escaped = "".join(f"\\x{byte:02x}" for byte in break_.encode())
        assert escaped in old, ascii(old)


def test_controls_are_written_as_utf8_bytes_and_read_back() -> None:
    text = "a\x85b\u2028c\x00d\té"
    line = format_line("tx.start", {"kind": "aprs", "text": text}, 1.0, 1)
    assert line.endswith('text="a\\xc2\\x85b\\xe2\\x80\\xa8c\\x00d\\x09é"'), line
    assert parse_line(line).values["text"] == text
    assert _doc_python()["parse"](line)["values"]["text"] == text
    # a damaged byte is replaced, not raised about
    broken = '~1 1.000 1 I tx.start text="\\xe2\\x80 x"'
    assert parse_line(broken).values["text"] == "\ufffd x"
    assert _doc_python()["parse"](broken)["values"]["text"] == "\ufffd x"


@needs_node
def test_javascript_reader_decodes_the_same() -> None:
    lines = [
        '~1 1.000 1 I tx.start text="a\\xc2\\x85b\\xe2\\x80\\xa8 \\xef\\xbb\\xbf \\xe2\\x80 \\\\x41"\r',
        "~1 1.000 2 I a.b x=1\r\n",
    ]
    got = _node("console.log(JSON.stringify(rows.map(parse)));\n", lines)
    parse = _doc_python()["parse"]
    assert got == [parse(line) for line in lines]


@pytest.mark.parametrize(
    ("values", "want"),
    [
        ({"why": '"a b\x85c\u2028d\x7f', "text": "x y"}, 'why=_a_b_c_d_ text="x y"'),
        ({"why": "", "text": "x y"}, 'why= text="x y"'),
    ],
)
def test_an_unquoted_value_holds_no_blank_control_or_leading_quote(values: dict, want: str) -> None:
    line = format_line("ui.reject", {"why": values["why"], "what": values["text"]}, 1.0, 1)
    assert line.endswith(want.replace("text=", "what=")), line


@needs_node
def test_the_three_readers_agree_on_odd_characters() -> None:
    lines = ['~1 1.000 1 I a.b text="x"' + tail for tail in ("", " ", "\t", "\u2028", "\ufeff")]
    lines += ["~\u0663", "~1 86\u0663.000 1 I a.b"]
    lines += ['~1 1.000 1 I a.b text="x\\\u2028y"']
    doc = [_doc_python()["parse"](line) for line in lines]
    assert _node("console.log(JSON.stringify(rows.map(parse)));\n", lines) == doc
    full = [parse_line(line) for line in lines]
    assert [x.format == "new" for x in full] == [x is not None for x in doc]
    assert [x.broken for x in full[:5]] == [x["broken"] for x in doc[:5]]
    assert [x["broken"] for x in doc[:5]] == [False, False, False, True, True]


# ---------------------------------------------------------------- lines end at \n only

MESSAGE = "00:00:08 MH-LoRa 064 : xE9F11102 H02 S0 T1 M00 DK5EN-91>*:a\rb\u2028c\x0cd HW:03 MOD:3/8"


@pytest.fixture
def recording(tmp_path: Path) -> Path:
    path = tmp_path / "DK5EN-90.log"
    path.write_bytes(f"{MESSAGE}\r\n~1 2.000 1 I gw.rx kind=BEAT\r\n".encode())
    return path


def _want(lines: list[str]) -> None:
    assert [x.removesuffix("\n") for x in lines] == [
        MESSAGE,
        "00:00:00 [BEAT] Heartbeat from server",
    ]


def test_readers_split_at_line_feed_only(recording: Path) -> None:
    import onrx_matrix
    import own_echo_bench
    import syncword_ab

    with open(recording, encoding="utf-8", errors="replace") as fh:  # universal newlines
        _want(list(meshlog_input.classic_lines(fh)))
    with meshlog_input._classic.open_classic(recording) as fh:
        _want(list(fh))
    _want(list(meshlog_input.classic_lines(meshlog_input.log_lines(recording))))
    _want(onrx_matrix.read_log_lines(recording))
    _want(own_echo_bench.read_log_lines(recording))
    stamped = recording.read_bytes().replace(b"\n00:", b"\n1.0 00:").replace(b"\n~", b"\n1.0 ~")
    recording.write_bytes(b"1.0 " + stamped)
    _want([line for _, line in syncword_ab.load_logs(recording.parent)["DK5EN-90"]])


@pytest.mark.parametrize(
    "tool",
    "gwack_bench heaptrace onrx_matrix ota_regression own_echo_bench rx_stall_bench syncword_ab"
    " syncword_passive".split(),
)
def test_no_log_is_split_with_splitlines(tool: str) -> None:
    source = (TOOLS / "bench" / f"{tool}.py").read_text(encoding="utf-8")
    calls = [x for x in source.splitlines() if "splitlines()" in x and "stdout" not in x]
    assert not [x for x in calls if "read_text" in x or "classic" in x or "fh.read" in x]


def test_the_document_says_what_ends_a_line() -> None:
    assert "**What ends a line:**" in FORMAT_DOC
    assert 'errors="replace", newline="\\n"' in FORMAT_DOC


# ---------------------------------------------------------------- events without an old form


def _tool(code: str, cwd: Path) -> subprocess.CompletedProcess[str]:
    head = f"import sys; sys.path.insert(0, {str(TOOLS)!r})\n"
    return subprocess.run(
        [sys.executable, "-c", head + code], cwd=cwd, capture_output=True, text=True, check=True
    )


UNKNOWN = "~1 1.000 1 I no.such a=1\\n~1 1.001 2 I no.such a=1\\n~1 1.002 3 I other.one\\n"
SUMMARY = "meshlog: 3 events without an old line (no.such 2, other.one 1)\n"


@pytest.mark.parametrize(
    "code",
    [
        "from meshlog_input import classic_lines\nlist(classic_lines(open('a.log')))\n"
        "list(classic_lines(open('a.log')))\n",  # a second pass is not counted twice
        "from meshlog_input import classic_bytes\nlist(classic_bytes(open('a.log', 'rb')))\n",
        "from meshlog_input import ClassicTranslator\nlive = ClassicTranslator()\n"
        "for line in open('a.log'):\n    live.feed(line)\n",
    ],
    ids=["file", "binary", "live"],
)
def test_events_without_old_line_are_reported_once(code: str, tmp_path: Path) -> None:
    (tmp_path / "a.log").write_text(UNKNOWN.replace("\\n", "\n"))
    run = _tool(code, tmp_path)
    assert (run.stdout, run.stderr) == ("", SUMMARY)


def test_nothing_is_reported_where_nothing_is_left_out(tmp_path: Path) -> None:
    (tmp_path / "a.log").write_text("~1 1.000 1 I gw.rx kind=BEAT\nold\n")
    code = "from meshlog_input import classic_lines, classic_view\n"
    code += "list(classic_lines(open('a.log')))\nclassic_view(b'~1 1.000 1 I no.such\\n')\n"
    assert _tool(code, tmp_path).stderr == ""


@pytest.mark.parametrize(
    ("event", "values", "want"),
    [
        (
            "rx.drop",
            "why=crc rssi=-118 snr=-9 len=61",
            "[LOG] ERR rssi=-118 snr=-9 len=61 ferr=0 t=2500",
        ),
        ("rx.debug", "what=crc rssi=-118 snr=-9", "[MC-DBG] RX_ERROR rssi=-118 snr=-9 ts=2500"),
        (
            "tx.start",
            "msg=E9F11102 type=! hop=02 prio=3 src=r wait=1 q=4 cad=0 len=64",
            "[LOG] TX xE9F11102 ! H02 prio=3 src=r wait=1 q=4 cad=0 len=64 t=2500",
        ),
        (
            "relay.queue",
            "msg=E9F11102 type=! hop=02 res=tx prio=3",
            "[LOG] RLY xE9F11102 ! H02 q=tx prio=3 slot=0",
        ),
        ("sys.heap", "free=1 min=2 max_alloc=3", "[HEAP];00:00:00;1;2;3;(mon)"),
        ("gw.keep", "", "[GW];keep;tx;ok;1;ms;2500"),
    ],
)
def test_a_missing_side_value_does_not_make_a_line_vanish(
    event: str, values: str, want: str
) -> None:
    [old] = _old(f"~1 2.500 1 I {event} {values}".rstrip())
    assert old.removeprefix("00:00:00 ").removeprefix("00:00:00;") == want


@pytest.mark.parametrize(
    "line",
    [
        "rx.drop why=crc len=61",
        "ring.stat kind=stat util=8",
        "sys.heap free=1 max_alloc=3",
        "tx.start msg=E9F11102 type=! hop=02 prio=3 src=r wait=1 cad=0 len=64",
        "relay.queue msg=E9F11102 type=! res=tx prio=3",
        "rx.pkt via=mh type=: msg=E9F11105 src=DK5EN-91 dst=9999 text=hi",
        "rx.pkt via=mh type=: msg=E9F11105 len=9 hop=01 src=DK5EN-91 dst=9999 text=hi",
        "nbr.rec kind=ME up=3 src=DK5EN-91 type=P cnt=5",
    ],
)
def test_a_missing_reading_is_never_shown_as_zero(line: str) -> None:
    """A tool cannot tell an invented 0 from a measured one: no line, and it is counted."""
    dropped: Counter[str] = Counter()
    old = list(classic_lines([f"~1 2.500 1 I {line}"], dropped))
    if old:  # another old wording that needs no more than what is there
        assert not re.search(r"(?:^|[^0-9.])0+(?![0-9.x:])", old[0].removeprefix("00:00:00")), old
    else:
        assert dropped.total() == 1


# ---------------------------------------------------------------- the millis stamp


def test_no_event_repeats_the_uptime() -> None:
    assert not [e.name for e in EVENTS.values() if "ms" in e.values]
    assert EVENTS["instr.heap_step"].values["at_ms"] == "int"
    assert EVENTS["instr.sensor"].values["took_ms"] == "int"


def test_old_stamps_that_are_not_the_time_of_the_line_stay_values() -> None:
    for old, name, value in (
        ("[SENS];read_ms;bme280;12", "took_ms", 12),
        (
            "[MC-DBG] RX_SILENCE t=300 mode=RX drv=na st=0 irq=0 err=0 rssi_inst=-1 cad=0/0 restarts=0",
            "dur_s",
            300,
        ),
    ):
        assert parse_line(old).values[name] == value, old


def test_convert_writes_ms_only_where_the_uptime_differs() -> None:
    old = [
        "[GW];keep;tx;ok;1;ms;5000000",
        "[GW];keep;tx;ok;1;ms;4999000",  # printed late: the uptime may not step back
        "[GW];keep;tx;ok;1;ms;5030000",
        "[GW];keep;tx;ok;1;ms;700",  # the node restarted without a boot line
    ]
    new = list(convert_lines([x + "\n" for x in old]))
    assert [(parse_line(x).uptime, parse_line(x).values.get("ms")) for x in new] == [
        (5000.0, None),
        (5000.0, 4999000),
        (5030.0, None),
        (0.7, None),
    ]
    assert [line.reboot for line in read_log(new)] == [False, False, False, True]
    assert list(classic_lines(new)) == old


def test_every_tail_value_that_exists_is_printed() -> None:
    for name in TAIL:
        values = {**PACKET, "text": "x", **{k: v for k, v in TAIL.items() if k != name}}
        [old] = _old(format_line("rx.pkt", values, 2.5, 1))
        assert old.endswith(" t=2500"), old
        back = parse_line(old)
        assert not back.broken and back.values == {**values, "ms": 2500}, old
    [old] = _old(format_line("rx.pkt", {**PACKET, "text": "x"}, 2.5, 1))
    assert " t=" not in old


def test_the_derived_stamp_wraps_like_millis() -> None:
    [old] = _old("~1 4294967.800 1 I gw.keep ok=1")
    assert old == "[GW];keep;tx;ok;1;ms;504"


# ---------------------------------------------------------------- secrets


def test_the_pairing_code_is_in_no_event(tmp_path: Path) -> None:
    old, new = tmp_path / "old.log", tmp_path / "new.log"
    old.write_text("Server PassKeyRequest <123456>\n")
    convert(old, new)
    assert "ble.passkey" in new.read_text() and "123456" not in new.read_text()
    assert not EVENTS["ble.passkey"].values
    campaign = (ROOT / "docs" / "campaign-log-format-20261222.md").read_text(encoding="utf-8")
    for text in (FORMAT_DOC, campaign):
        assert re.search(r"password,\s+(a\s+)?key\s+or\s+(a\s+)?PIN", text) and "{MCP}" in text


# ---------------------------------------------------------------- an older Python


def test_an_older_python_gets_one_line(tmp_path: Path) -> None:
    code = f"import sys; sys.path.insert(0, {str(TOOLS)!r}); sys.version_info = (3, 10, 9)\n"
    code += "import meshlog_input\n"
    run = subprocess.run([sys.executable, "-c", code], capture_output=True, text=True, check=False)
    assert run.returncode == 1 and run.stderr.count("\n") == 1
    assert "needs Python 3.11" in run.stderr and "3.10" in run.stderr
    assert "Python 3.11 or newer" in FORMAT_DOC


# ---------------------------------------------------------------- the node time before sys.clock


@pytest.mark.parametrize(
    ("stamp", "clock"),
    [
        ("", "00:00:00"),
        ("12:00:08 ", "00:00:00"),  # a time of day without a date
        ("2026-12-23 12:00:08.114  ", "12:00:08"),
        ("[20810.12h.00m.08s.114] ", "12:00:08"),
    ],
)
def test_node_time_before_the_first_clock_line(stamp: str, clock: str) -> None:
    [old] = _old(stamp + "~1 7200.000 1 I gw.rx kind=BEAT")
    assert old == f"{stamp}{clock} [BEAT] Heartbeat from server"


# ---------------------------------------------------------------- lines out of order

SWAPPED = [
    "~1 9.000 4 I sys.clock time=2026-12-23T12:00:00",
    "~1 10.000 5 I gw.rx kind=BEAT",
    "~1 10.001 7 I gw.rx kind=BEAT",
    "~1 10.001 6 I gw.rx kind=BEAT",  # overtaken
    "~1 10.002 8 I gw.rx kind=BEAT",
]
#: (gap, reboot, late) after a first line `~1 100.000 100`
STEPS = [
    ("~1 98.000 84", (0, True, False)),  # 16 back, but never missing: a restart
    ("~1 9000.000 94", (0, True, False)),  # back in number, forward in time
    ("~1 100.000 83", (0, True, False)),  # 17 back
    ("~1 97.999 99", (0, True, False)),  # lower by more than 2 s
    ("~1 99.999 101", (0, True, False)),  # forward and lower
]


def _flags(line: str) -> tuple:
    full = list(read_log(["~1 100.000 100 I a.b", line + " I a.b"]))[1]
    mine = list(_doc_python()["read"](["~1 100.000 100 I a.b", line + " I a.b"]))[1]
    assert (mine["gap"], mine["reboot"], mine["late"]) == (full.gap, full.reboot, full.late)
    return full.gap, full.reboot, full.late


@pytest.mark.parametrize(("line", "want"), STEPS)
def test_the_window_of_a_late_line(line: str, want: tuple) -> None:
    assert _flags(line) == want


def test_a_late_line_is_no_reboot_and_no_loss(tmp_path: Path, capsys) -> None:
    full = list(read_log(SWAPPED))
    assert [x.reboot for x in full] == [False] * 5
    assert [x.late for x in full] == [False, False, False, True, False]
    assert [x.gap for x in full] == [0, 0, 1, 0, 0]
    assert all(x.wall for x in full)
    mine = list(_doc_python()["read"](SWAPPED))
    assert [(x["gap"], x["late"], x["wall"]) for x in mine] == [
        (x.gap, x.late, x.wall) for x in full
    ]
    path = tmp_path / "a.log"
    path.write_text("\n".join(SWAPPED) + "\n")
    assert main(["stats", str(path)]) == 0
    assert "lost by number 0, reboots 0" in capsys.readouterr().out
    assert [x[:8] for x in classic_lines(SWAPPED)] == ["12:00:01"] * 4


WINDOW = [  # after `~1 100.000 100` and `~1 102.000 120`
    ("~1 100.000 104", (0, False, True)),  # 16 back, 2 s lower, was missing
    ("~1 101.000 103", (0, True, False)),  # 17 back
    ("~1 99.999 110", (0, True, False)),  # lower by more than 2 s
    ("~1 102.001 110", (0, True, False)),  # higher than the newest line
]


@pytest.mark.parametrize(("line", "want"), WINDOW)
def test_only_a_missing_number_can_be_late(line: str, want: tuple) -> None:
    lines = ["~1 100.000 100 I a.b", "~1 102.000 120 I a.b", line + " I a.b", line + " I a.b"]
    full = [(x.gap, x.reboot, x.late) for x in read_log(lines)]
    mine = [(x["gap"], x["reboot"], x["late"]) for x in _doc_python()["read"](lines)]
    assert full == mine and full[2] == want
    if want[2]:
        assert full[3] == (0, True, False)  # it came already


def test_every_boot_of_a_boot_loop_counts() -> None:
    lines = [f"~1 {n / 10:.3f} {n} I a.b" for _ in range(5) for n in range(1, 13)]
    assert sum(x.reboot for x in read_log(lines)) == 4
    assert sum(x["reboot"] for x in _doc_python()["read"](lines)) == 4


@needs_node
def test_javascript_read_counts_and_never_throws() -> None:
    lines = SWAPPED + [line + " I a.b" for line, _ in STEPS] + ["~1 999999999999.000 5 I a.b", "x"]
    lines += [f"~1 {n / 10:.3f} {n} I a.b" for _ in range(3) for n in range(1, 13)]
    for line, _ in WINDOW:
        lines += ["~1 100.000 100 I a.b", "~1 102.000 120 I a.b", line + " I a.b"]
    lines += SWAPPED[:1] + ["~1 999999999999.000 5 I a.b"]
    got = _node("console.log(JSON.stringify([...read(rows)]));\n", lines)
    mine = list(_doc_python()["read"](lines))
    assert [(x["gap"], x["reboot"], x["late"]) for x in got] == [
        (x["gap"], x["reboot"], x["late"]) for x in mine
    ]
    walls = [x["wall"] and x["wall"].isoformat(timespec="milliseconds") for x in mine]
    assert [x["wall"] for x in got] == walls
    assert walls[-1] is None and walls[1] == "2026-12-23T12:00:01.000"


def test_the_document_reader_survives_a_huge_uptime() -> None:
    lines = ["~1 1.000 1 I sys.clock time=2026-12-23T12:00:00", "~1 999999999999.000 2 I gw.rx"]
    assert [x["wall"] for x in _doc_python()["read"](lines)][1] is None


# ---------------------------------------------------------------- contracts


def test_the_length_contract_and_the_examples() -> None:
    assert "at most 600 bytes" in FORMAT_DOC and "ends with `...`" in FORMAT_DOC
    events = (ROOT / "docs" / "log-format-events.md").read_text(encoding="utf-8")
    assert max(len(x.encode()) + 2 for x in events.splitlines() if x.startswith("~1 ")) <= 600


CORE = (
    "rx.pkt tx.pkt relay.queue tx.start tx.done tx.fail rx.drop msg.ack ring.stop gw.pkt gw.state"
    " wifi.state eth.state sys.boot sys.ready sys.reset sys.heap sys.clock nbr.rec batt.state"
    " gps.fix"
)


def test_the_promise_of_stability_names_the_core_events() -> None:
    assert {e.name for e in EVENTS.values() if e.core} == set(CORE.split())
    section = FORMAT_DOC.split("## 7. Promise of stability")[1]
    listed = section.split("The core events are")[1].split("[log-format-events.md]")[0]
    assert set(re.findall(r"`([a-z_]+\.[a-z_]+)`", listed)) == set(CORE.split())
    events = (ROOT / "docs" / "log-format-events.md").read_text(encoding="utf-8")
    marked = re.findall(r"### `([^`]+)`\n\n.*\n\n- Level: .\n- Core: yes", events)
    assert set(marked) == set(CORE.split())


def test_ring_status_keeps_the_size_of_the_dedup_table() -> None:
    old = "[MC-DBG] RING_STATUS queued=1 pending=2 retrying=0 done=3 dedup=7/100"
    new = list(convert_lines([old + "\n"]))
    assert list(classic_lines(new)) == [old]


# ---------------------------------------------------------------- unfinished lines

HEAD = b"~1 86400.000 1 I tx.start msg=E9F11102 type=! hop=02 prio=3"
BOOT = [
    b"ets Jul 29 2019 12:21:46",
    b"rst:0x1 (POWERON_RESET),boot:0x13",
    b"ESP-ROM:esp32s3-20210327",
    b"E (123) wifi: panic",
    b"~1 0.100 0 I sys.boot resetreas=1",
]


@pytest.mark.parametrize("boot", BOOT)
def test_a_line_a_restart_wrote_into_stays_whole(boot: bytes) -> None:
    line = HEAD + boot + b"\r\n"
    assert meshlog_input.split_held(line) == (line, b"")


@pytest.mark.parametrize("words", [*BOOT, b"Guru Meditation Error", b"~1 99.000 8 W sys.reset x=1"])
def test_a_radio_message_is_not_cut_wherever_a_read_ends(words: bytes) -> None:
    line = b'~1 1.000 1 I rx.pkt msg=E9F11102 text="hi ' + words + b' x"\r\n'
    for at in range(1, len(line)):
        hold = meshlog_input.LineHold(lambda: 0.0)
        first, second = hold.push(line[:at]), hold.push(line[at:])
        assert (first, second) == ((b"", []), (line, [])), at


def test_a_long_line_is_split_in_no_time() -> None:
    start = time.monotonic()
    meshlog_input.split_held(b"~1 " + b"ets Jul 29 201 ~1 1.0 " * 9000 + b"\n")
    assert time.monotonic() - start < 1


def test_a_held_line_is_given_up_after_two_seconds() -> None:
    now = [0.0]
    hold = meshlog_input.LineHold(lambda: now[0])
    assert hold.push(HEAD) == (b"", [])
    now[0] = 1.9
    assert hold.push(b"") == (b"", [])
    now[0] = 2.0
    assert hold.push(b"") == (b"", [HEAD])
    assert hold.push(b"later\n") == (b"later\n", []) and hold.flush() == b""


class Port:
    """Hands out the pieces; `None` is a lost connection, after the last one the reader stops."""

    def __init__(self, pieces: list, stop: threading.Event) -> None:
        self.pieces, self.stop = list(pieces), stop

    def readline(self) -> bytes:
        if not self.pieces:
            self.stop.set()
            return b""
        piece = self.pieces.pop(0)
        if piece is None:
            import serial

            raise serial.SerialException("gone")
        return piece

    def open(self) -> None:
        pass

    close = open


def test_serial_monitor_writes_the_unfinished_line(monkeypatch) -> None:
    lost = type("SerialException", (OSError,), {})
    monkeypatch.setitem(sys.modules, "serial", types.SimpleNamespace(SerialException=lost))
    import serial_monitor

    monkeypatch.setattr(serial_monitor.serial, "SerialException", lost, raising=False)
    monkeypatch.setattr(serial_monitor.time, "sleep", lambda s: None)
    stop, log, seen = threading.Event(), io.StringIO(), []
    monitor = types.SimpleNamespace(process_line=seen.append)
    port = Port([HEAD, None, HEAD + BOOT[0] + b"\r\n", HEAD], stop)
    with contextlib.redirect_stdout(io.StringIO()):
        serial_monitor.reader_thread(port, monitor, log, stop)
    head = HEAD.decode()
    # lost connection, a line with boot text in it, end of the reader
    assert [x.split("  ", 1)[1] for x in log.getvalue().splitlines()] == [
        head,
        head + BOOT[0].decode(),
        head,
    ]
    assert head not in seen  # no cut line reaches the pattern search


def test_tdeck_session_writes_the_unfinished_line(tmp_path: Path) -> None:
    import tdeck_harness

    session = tdeck_harness.TDeckSession(port="/dev/none", log_path=tmp_path / "a.log")
    session.ser = Port([HEAD], session._stop)
    session._reader_loop()
    session._logf.close()
    assert (tmp_path / "a.log").read_text().split(" ", 1)[1] == HEAD.decode() + "\n"
    assert session.lines == []


def test_ota_lowheap_session_writes_the_unfinished_line(tmp_path: Path, monkeypatch) -> None:
    import mc_console
    import ota_lowheap_trigger

    console = types.SimpleNamespace(connect=lambda: b"", close=lambda: None)
    monkeypatch.setattr(mc_console, "Console", lambda *a, **k: console)
    session = ota_lowheap_trigger.Session("DK5EN-90", "127.0.0.1", tmp_path / "a.log")
    assert session._ingest(HEAD) == []
    session.connect()  # the line the lost connection cut
    assert session._ingest(HEAD + b"x") == []
    session.close()
    rows = (tmp_path / "a.log").read_text().splitlines()
    assert [x.split(" ", 2)[2] for x in rows if "~1" in x] == [HEAD.decode(), HEAD.decode() + "x"]


def test_console_golden_keeps_the_unfinished_line() -> None:
    import console_golden

    class Transport:
        pieces: list[bytes] = []

        def send(self, text: str) -> None:
            self.pieces = [b"ok\r\n" + HEAD]

        def read(self, timeout: float) -> bytes:
            return self.pieces.pop(0) if self.pieces else b""

    answers, chatter = console_golden.drive(
        Transport(),
        ["--info"],
        quiet=0.1,
        cap=0.5,
        settle_min=0.0,
        settle_quiet=0.05,
        settle_max=0.1,
    )
    assert answers == [("--info", ["ok"])] and chatter == [HEAD.decode()]
