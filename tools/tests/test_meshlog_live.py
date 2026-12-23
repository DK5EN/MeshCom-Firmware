"""LOG-FORMAT-01: recorder stamps, the live translator and the live bench readers.

Every live reader is fed by hand, without port or node, once with old lines and once with the same
lines in the new format (cut in the middle where the transport can do that). Matching must see the
same, the raw log must keep what came in.
"""

from __future__ import annotations

import contextlib
import datetime as dt
import io
import json
import queue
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

from meshlog_input import ClassicTranslator, classic_view, split_held  # noqa: E402

from tools.meshlog import classic_lines, parse_line  # noqa: E402
from tools.meshlog.writer import convert, convert_lines  # noqa: E402

NEW = "~1 5.000 1 I gw.rx kind=BEAT"
FORMAT_DOC = (ROOT / "docs" / "log-format.md").read_text(encoding="utf-8")


def _block(language: str) -> str:
    return re.findall(rf"^```{language}\n(.*?)^```$", FORMAT_DOC, re.M | re.S)[0]


def _minimal():
    space: dict = {}
    exec(compile(_block("python"), "log-format.md", "exec"), space)
    return space["parse"]


def _grep(text: str) -> bool:
    """loganalyse.sh's own test for "this file holds new lines"."""
    script = (TOOLS / "loganalyse.sh").read_text(encoding="utf-8")
    pattern = re.search(r"grep -qE '([^']*~1[^']*)'", script)[1]
    run = subprocess.run(
        ["grep", "-qE", pattern], input=(text + "\n").encode(), env={"LC_ALL": "C"}, check=False
    )
    assert run.returncode in (0, 1)
    return run.returncode == 0


# ---------------------------------------------------------------- recorder stamps

WHEN = dt.datetime(2026, 9, 24, 12, 0, 8, 114000)

#: recorder -> the stamp it writes in front of a node's line, blanks included
STAMPS = {
    "no stamp": "",
    "meshlogger, serial_capture, serial_monitor": "2026-09-24 12:00:08.114  ",
    "toggle_soak": "2026-09-24T12:00:08.114  ",
    "usb_logger": "2026-09-24T12:00:08.114     1234  ",
    "hmac_connect": "[2026-09-24 12:00:08.114] ",
    "ota_regression, ota_lowheap_trigger": "2026-09-24 12:00:08 ",
    "rak_harness, gwrx_bench, conlog, gwseriallog": "12:00:08 ",
    "tdeck_harness, rx_stall_bench": "12:00:08.114 ",
    "syncword_ab": "1798027208.114 ",
    "PuTTY-like raw terminal": "[20810.12h.00m.08s.114] ",
    "relay_latency_bench": "12.345 S ",
    "index": "[1] ",
    "epoch seconds": "1798027208 ",
    "zulu, offset, tab": "2026-09-24T12:00:08+02:00\t",
    "zulu": "2026-09-24T12:00:08Z ",
    "48 characters": "1" * 47 + " ",
}


@pytest.mark.parametrize("stamp", STAMPS.values(), ids=STAMPS)
def test_every_reader_takes_the_stamp(stamp: str) -> None:
    text = stamp + NEW
    line = parse_line(text)
    assert (line.format, line.event, line.broken, line.prefix) == ("new", "gw.rx", False, stamp)
    got = _minimal()(text)
    assert got and got["event"] == "gw.rx" and not got["broken"]
    assert _grep(text)
    translated = ClassicTranslator().feed(text + "\r\n")
    assert translated.startswith(stamp) and translated.endswith("\r\n") and "~1" not in translated


#: lines that only contain the marker: chat text, echoes, other words or too much in front of it
NOT_NEW = [
    "12:00:00 MH-LoRa 064 : xE9F11102 H02 S0 T1 M00 DK5EN-91>*:~1 5.000 1 I gw.rx kind=BEAT HW:03",
    "[LOG] ~1 5.000 1 I gw.rx kind=BEAT",
    "12:00:00 OnRxDone ~1 5.000 1 I gw.rx",
    "[MSG] ~1 5.000 1 I gw.rx",
    "text ~1 5.000 1 I gw.rx",
    ">> " + NEW,
    "12:00:00~1 5.000 1 I gw.rx",
    "1" * 48 + " " + NEW,
    "12.345 X " + NEW,  # only the two letters relay_latency_bench writes
    "note 12.345 S " + NEW,
    "12:00:00 [rak] " + NEW,  # a4_net_checks' own run log
]


@pytest.mark.parametrize("text", NOT_NEW)
def test_an_old_line_is_never_taken_for_a_new_one(text: str) -> None:
    assert parse_line(text).format != "new"
    assert _minimal()(text) is None
    assert list(classic_lines([text])) == [text]
    assert not _grep(text)


@pytest.mark.skipif(shutil.which("node") is None, reason="node is not installed")
def test_javascript_reader_takes_the_same_stamps() -> None:
    rows = [stamp + NEW for stamp in STAMPS.values()] + NOT_NEW
    driver = (
        "const rows = require('fs').readFileSync(0, 'utf8').split('\\n');\n"
        "console.log(JSON.stringify(rows.map(r => (parse(r) || {}).event || null)));\n"
    )
    run = subprocess.run(
        ["node", "-e", _block("js") + driver],
        input="\n".join(rows),
        capture_output=True,
        text=True,
        check=True,
        timeout=60,
    )
    assert json.loads(run.stdout) == ["gw.rx"] * len(STAMPS) + [None] * len(NOT_NEW)


def test_hostile_stamps_stay_fast() -> None:
    hostile = [
        "1 " * 100_000 + "~",
        "[1.1h.1m.1s.1] " * 20_000 + NEW,
        "[" * 200_000,
        "9" * 200_000 + " ~1",
        "[1." + "1" * 200_000 + "h",
        " " * 200_000 + "x",
    ]
    start = time.monotonic()
    for text in hostile:
        parse_line(text)
        _minimal()(text)
    assert time.monotonic() - start < 5.0


def test_known_stamps_keep_their_host_time() -> None:
    for name in ("meshlogger, serial_capture, serial_monitor", "hmac_connect"):
        assert parse_line(STAMPS[name] + NEW).host_time == WHEN
    assert parse_line(STAMPS["syncword_ab"] + NEW).host_time is not None
    for name in ("rak_harness, gwrx_bench, conlog, gwseriallog", "usb_logger", "index"):
        assert parse_line(STAMPS[name] + NEW).host_time is None


# ---------------------------------------------------------------- the translator


def test_translator_keeps_the_clock_and_counts_what_has_no_old_line() -> None:
    dropped: Counter[str] = Counter()
    translator = ClassicTranslator(dropped)
    old = "[GW];keep;tx;ok;1\r\n"
    assert translator.feed(old) is old
    assert translator.feed("~1 10.000 1 I sys.clock time=2026-09-24T23:59:50\n") is None
    assert translator.feed("~1 11.000 2 I no.such a=1\n") is None
    assert translator.feed('~1 25.500 3 I tx.debug what=aprs_text text="x"') == "00:00:05 TX-APRS:x"
    assert (
        translator.feed("~1 1.000 0 I tx.debug what=aprs_text text=y\n") == "00:00:00 TX-APRS:y\n"
    )
    assert dropped == {"no.such": 1}


def test_split_held_keeps_only_an_unfinished_new_line() -> None:
    assert split_held(b"a\n~1 2.0") == (b"a\n", b"~1 2.0")
    assert split_held(b"~") == (b"", b"~")
    assert split_held(b"a\nold piece") == (b"a\nold piece", b"")
    assert split_held(b"~1 x\n") == (b"~1 x\n", b"")
    assert split_held(b"~" * 9000) == (b"~" * 9000, b"")
    assert classic_view(b"old\r\n~1 1.000 1 I sys.ready what=client\r\n~1 2.0") == (
        b"old\r\n[INIT]...CLIENT STARTED\r\n"
    )


# ---------------------------------------------------------------- live readers

OLD = [
    "[BOOT];ready;ms;12345;ip;0;eth;1",
    "[INIT]...CLIENT STARTED",
    "[INSTR-LOOP] gap ms 500 in web section_ms 400 sections_ms 450",
    "[HEAP];00:00:00;182340;180000;110580;(mon)",
    "[RETX] DM-ACK for retid:1 stop retransmit msg-id:E9F11101",
    "[MC-DBG] RX_DEDUP_NEW msg_id=E9F11101",
    "[MC-DBG] RING_WRITE slot=1 type=3A status=01 len=40 msg_id=E9F11101 queued=1/1 src=rx_relay",
    "[AIRGAP];on",  # a command answer: stays as it is
]
NEW_LINES = [line.rstrip("\n") for line in convert_lines([x + "\n" for x in OLD])]


def _bytes(lines: list[str]) -> bytes:
    return "".join(x + "\r\n" for x in lines).encode()


def _chunks(data: bytes, size: int = 7) -> list[bytes]:
    return [data[i : i + size] for i in range(0, len(data), size)]


def _cut_lines(data: bytes) -> list[bytes]:
    """What `readline()` with a timeout can return: every new line in two pieces."""
    out = []
    for line in data.splitlines(keepends=True):
        out += [line[:5], line[5:]] if line.startswith(b"~") else [line]
    return out


class Feed:
    """A port or socket that hands out the pieces and then fails like a closed one."""

    def __init__(self, pieces: list[bytes]) -> None:
        self.pieces = list(pieces)

    def _next(self, *_: object) -> bytes:
        if not self.pieces:
            raise OSError("closed")
        return self.pieces.pop(0)

    read = readline = recv = _next

    def write(self, data: bytes) -> int:
        return len(data)

    def flush(self) -> None:
        pass

    def close(self) -> None:
        pass


def test_the_new_input_is_new() -> None:
    assert sum("~1 " in x for x in NEW_LINES) == len(OLD) - 1
    assert list(classic_lines(NEW_LINES)) == OLD


def _raw_of(log: Path, stamp_fields: int = 1) -> list[str]:
    return [x.split(" ", stamp_fields)[stamp_fields] for x in log.read_text().splitlines()]


def test_tdeck_and_oled_session(tmp_path: Path) -> None:
    import oled_harness
    import tdeck_harness

    def run(pieces: list[bytes], name: str) -> list[str]:
        session = tdeck_harness.TDeckSession(port="/dev/none", log_path=tmp_path / name)
        assert issubclass(oled_harness.OledSession, tdeck_harness.TDeckSession)
        session.ser = Feed(pieces)
        session._reader_loop()
        session._logf.close()
        return [line for _, _, line in session.lines]

    assert run(_bytes(OLD).splitlines(keepends=True), "old.log") == OLD
    assert run(_cut_lines(_bytes(NEW_LINES)), "new.log") == OLD
    assert _raw_of(tmp_path / "new.log") == NEW_LINES


def test_rak_session(tmp_path: Path) -> None:
    import rak_harness

    def run(lines: list[str], name: str) -> list[str]:
        session = rak_harness.RakSession("/dev/none", log_path=tmp_path / name, dtr=False)
        session.ser = Feed(_chunks(_bytes(lines)))
        session.pump(5.0)
        session._logf.close()
        return [line for _, line in session.lines]

    assert run(OLD, "old.log") == OLD
    assert run(NEW_LINES, "new.log") == OLD
    assert _raw_of(tmp_path / "new.log") == NEW_LINES


def test_syncword_capture_and_its_log_files(tmp_path: Path) -> None:
    import syncword_ab

    def run(lines: list[str], folder: Path) -> list[str]:
        folder.mkdir()
        capture = syncword_ab.Capture("DK5EN-90", folder / "DK5EN-90.log")
        for chunk in _chunks(_bytes(lines)):
            capture._feed(chunk)
        capture.logf.close()
        live = [line for _, line in capture.lines]
        assert [line for _, line in syncword_ab.load_logs(folder)["DK5EN-90"]] == live
        return live

    assert run(OLD, tmp_path / "old") == OLD
    assert run(NEW_LINES, tmp_path / "new") == OLD
    assert _raw_of(tmp_path / "new" / "DK5EN-90.log") == NEW_LINES


def test_gwrx_node_used_by_gwack_and_own_echo(tmp_path: Path) -> None:
    import gwrx_bench

    def run(lines: list[str], name: str) -> list[str]:
        transport = gwrx_bench.SerialTransport("X")
        transport.ser = Feed(_chunks(_bytes(lines)))
        node = gwrx_bench.Node("DK5EN-90", transport, tmp_path / name)
        node._reader(0)
        node.log.close()
        return node.lines

    assert run(OLD, "old.log") == OLD
    assert run(NEW_LINES, "new.log") == OLD
    assert _raw_of(tmp_path / "new.log") == NEW_LINES


def test_gwrx_reboot_guard_sees_a_new_format_boot_line() -> None:
    import gwrx_bench

    transport = gwrx_bench.SerialTransport("X")
    transport.ser = Feed([b"~1 0.100 0 I sys.boot resetreas=1\r\n"])
    node = gwrx_bench.Node("DK5EN-90", transport)
    node.watch_boot = True
    node._reader(0)
    assert node.rebooted.is_set() and node.boot_line == "[BOOT] RESETREAS=0x1"


class FakeConsole:
    def __init__(self, *_: object, **__: object) -> None:
        self.sock = None

    def connect(self) -> bytes:
        return b""

    def send(self, cmd: str) -> None:
        pass

    def close(self) -> None:
        pass


def test_rx_stall_capture_and_offline_files(tmp_path: Path, monkeypatch) -> None:
    import mc_console
    import rx_stall_bench

    monkeypatch.setattr(mc_console, "Console", FakeConsole)

    def run(lines: list[str], name: str) -> list[str]:
        capture = rx_stall_bench.NodeCapture("dut", "127.0.0.1", "DK5EN-90", tmp_path / name)
        capture._fh = capture.path.open("w")
        for chunk in _chunks(_bytes(lines)):
            capture._feed(chunk.decode())
        capture._fh.close()
        return capture.lines

    assert run(OLD, "old.log") == OLD
    assert run(NEW_LINES, "new.log") == OLD
    assert _raw_of(tmp_path / "new.log") == NEW_LINES

    seen = []
    monkeypatch.setattr(rx_stall_bench, "analyse", lambda dut, ref, **kw: seen.append((dut, ref)))
    monkeypatch.setattr(rx_stall_bench, "format_summary", lambda summary: "")
    args = types.SimpleNamespace(
        analyse=[tmp_path / "old.log", tmp_path / "new.log"],
        sender_log=None,
        sent=None,
        sender_call=None,
        arm="A",
        json=False,
    )
    rx_stall_bench.run_offline(args)
    old, new = ([x.split(" ", 1)[1] for x in part] for part in seen[0])
    assert old == OLD and new == OLD


ONRX = (
    "[INS] ONRX seq=7 total_us=900 print_us=100 bytes=64 len=64 irq_to_read_us=-4 ph=a:1,b:2"
    " uart_us=11 tcp_us=12 lost=3 txbuf=4096/1"
)


def test_onrx_file_reader_keeps_every_value(tmp_path: Path) -> None:
    import onrx_matrix

    old, new = tmp_path / "old.log", tmp_path / "new.log"
    old.write_text(f"[INS] ONRX_READY\n{ONRX}\n")
    convert(old, new)
    assert "~1 " in new.read_text()
    assert onrx_matrix.read_log_lines(new) == onrx_matrix.read_log_lines(old)
    parsed = onrx_matrix.parse_log(onrx_matrix.read_log_lines(new))["onrx"]
    assert parsed == onrx_matrix.parse_log(onrx_matrix.read_log_lines(old))["onrx"]
    assert (parsed[0]["irq_to_read_us"], parsed[0]["lost"], parsed[0]["txbuf_bytes"]) == (
        -4,
        3,
        4096,
    )


def test_relay_latency_reader() -> None:
    import relay_latency_bench

    def run(lines: list[str]) -> list[tuple]:
        con = types.SimpleNamespace(sock=Feed([*_chunks(_bytes(lines)), b""]))
        out: queue.Queue = queue.Queue()
        relay_latency_bench.Reader(con, "R", out).run()
        return [out.get_nowait()[2:] for _ in range(out.qsize())]

    assert run(OLD) == [(x, x) for x in OLD]
    assert run(NEW_LINES) == list(zip(NEW_LINES, OLD))


def test_ota_serial_session_used_by_ota_abort(tmp_path: Path) -> None:
    import ota_regression

    def run(lines: list[str], name: str) -> list[str]:
        session = ota_regression.SerialSession("x", tmp_path / name)
        session.ser = Feed(_chunks(_bytes(lines)))
        session._run()
        session.log_fh.close()
        return [line for _, line in session.lines]

    assert run(OLD, "old.log") == OLD
    assert run(NEW_LINES, "new.log") == OLD
    assert _raw_of(tmp_path / "new.log", 2) == NEW_LINES


def test_ota_lowheap_session_used_by_knockout(tmp_path: Path, monkeypatch) -> None:
    import mc_console
    import ota_lowheap_trigger

    monkeypatch.setattr(mc_console, "Console", FakeConsole)

    def run(lines: list[str], name: str) -> list[str]:
        session = ota_lowheap_trigger.Session("DK5EN-90", "127.0.0.1", tmp_path / name)
        data = _bytes(lines)
        # two drain windows, the border in the middle of a line
        cut = len(data) // 2 + 3
        out = session._ingest(data[:cut]) + session._ingest(data[cut:])
        session.log.close()
        assert out == session.lines
        return out

    assert "".join(run(OLD, "old.log")) == "".join(OLD)  # an old line at the border stays cut
    assert run(NEW_LINES, "new.log") == OLD
    assert _raw_of(tmp_path / "new.log", 2) == NEW_LINES


def test_heap_idle_capture(tmp_path: Path) -> None:
    import heap_idle

    def run(lines: list[str], name: str):
        pieces = _chunks(_bytes(lines))
        source = heap_idle._read_lines(
            lambda _: pieces.pop(0) if pieces else b"", 1.0, 0.2, boot_timeout_s=0.5
        )
        return heap_idle.run_capture(source, tmp_path / name)

    old, new = run(OLD, "old.log"), run(NEW_LINES, "new.log")
    assert new.samples == old.samples and len(new.samples) == 1
    assert (tmp_path / "new.log").read_text().splitlines() == NEW_LINES


def test_console_golden_keeps_log_lines_out_of_the_answers() -> None:
    import console_golden

    class Transport:
        def __init__(self, lines: list[str]) -> None:
            self.lines, self.pieces = lines, []

        def send(self, text: str) -> None:
            self.pieces = _chunks(_bytes(["...Call: <DK5EN-90>", *self.lines]), 64)

        def read(self, timeout: float) -> bytes:
            return self.pieces.pop(0) if self.pieces else b""

    def run(lines: list[str]):
        return console_golden.drive(
            Transport(lines),
            ["--info"],
            quiet=0.2,
            cap=1.0,
            settle_min=0.0,
            settle_quiet=0.05,
            settle_max=0.2,
        )

    log = ["[HEAP] 00:00:00 1 2 3 (mon)", "[WIFI];stall;dns;ms;5000;task;loop"]
    new = [x.rstrip("\n") for x in convert_lines([x + "\n" for x in log])]
    assert all(x.startswith("~1 ") for x in new)
    for lines in (log, new):
        answers, chatter = run(lines)
        assert answers == [("--info", ["...Call: <DK5EN-90>"])]
        assert chatter == lines


def _clock() -> types.SimpleNamespace:
    """A clock that moves half a second per look, so that waiting costs no time."""
    now = [0.0]

    def tick() -> float:
        now[0] += 0.5
        return now[0]

    return types.SimpleNamespace(time=tick, monotonic=tick, sleep=lambda s: None)


def test_identity_guard_waits_for_the_boot_in_both_formats(monkeypatch) -> None:
    import identity_guard

    boot = ["rst:0x1 (POWERON)", "CLIENT SETUP", "[BOOT];ready;ms;9000;ip;0;eth;0"]
    info = "...Call: <DK5EN-90>"
    new = [x.rstrip("\n") for x in convert_lines([x + "\n" for x in boot])]
    assert "~1 " in new[-1]

    def run(lines: list[str]) -> tuple[str, int]:
        got_ip = b"[WIFI] got_ip 192.0.2.1\r\n"

        class Port(Feed):
            sent = b""

            def open(self) -> None:
                pass

            def read(self, n: int) -> bytes:
                if self.sent.endswith(b"\n"):
                    return (info + "\r\n").encode() if not self.pieces else self.pieces.pop(0)
                return self.pieces.pop(0) if len(self.pieces) > keep else b""

            def write(self, data: bytes) -> int:
                self.sent += data
                return len(data)

        pieces = [
            _bytes(lines[:2]),
            *([b""] * 8),
            *_cut_lines(_bytes(lines[2:])),
            *([b""] * 4),
            got_ip,
        ]
        keep = 0
        port = Port(pieces)
        monkeypatch.setitem(sys.modules, "serial", types.SimpleNamespace(Serial=lambda: port))
        monkeypatch.setattr(identity_guard, "time", _clock())
        out = identity_guard.read_info_serial("/dev/cu.usbserial-x", timeout=2.0, boot_wait=60.0)
        return out, len(port.pieces)

    for lines in (boot, new):
        out, left = run(lines)
        assert left == 0 and "got_ip" in out and info in out
        assert all(x in out for x in lines)  # the returned text is what the node sent


@pytest.mark.parametrize("lines", [OLD, NEW_LINES], ids=["old", "new"])
def test_serial_session_finds_the_boot_marker(lines, monkeypatch, capsys) -> None:
    class Port(Feed):
        def open(self) -> None:
            pass

        def read(self, n: int) -> bytes:
            return self.pieces.pop(0) if self.pieces else b""

    port = Port(_chunks(_bytes(lines), 100))
    fake = types.SimpleNamespace(Serial=lambda: port, SerialException=OSError)
    monkeypatch.setitem(sys.modules, "serial", fake)  # pyserial is not needed for this
    import serial_session

    monkeypatch.setattr(serial_session, "serial", fake)
    monkeypatch.setattr(serial_session, "time", _clock())
    serial_session.main(["/dev/cu.usbserial-x", "--wait-boot", "--boot-marker", "ready"])
    out = capsys.readouterr()
    assert "boot_marker=[BOOT];ready" in out.err
    assert out.out.replace("\r", "").splitlines() == lines  # stdout is the raw capture


def test_serial_monitor_live_path() -> None:
    import serial_monitor

    def run(pieces: list[bytes]) -> tuple[list[str], str]:
        stop = threading.Event()
        seen: list[str] = []

        class Port:
            def readline(self) -> bytes:
                if len(pieces) == 1:
                    stop.set()
                return pieces.pop(0)

        log = io.StringIO()
        monitor = types.SimpleNamespace(process_line=seen.append)
        serial_monitor.reader_thread(Port(), monitor, log, stop)
        return seen, log.getvalue()

    with contextlib.redirect_stdout(io.StringIO()):
        old, _ = run(_bytes(OLD).splitlines(keepends=True))
        new, raw = run(_cut_lines(_bytes(NEW_LINES)))
    assert old == OLD and new == OLD
    assert [x.split("  ", 1)[1] for x in raw.splitlines()] == NEW_LINES


def _usb_port(monkeypatch, module, pieces: list[bytes]) -> None:
    """`serial.Serial()` of `module` hands out `pieces`; nothing is opened."""

    class Port(Feed):
        def __init__(self) -> None:
            super().__init__(pieces)

        def open(self) -> None:
            pass

    fake = types.SimpleNamespace(Serial=Port, SerialException=OSError)
    monkeypatch.setattr(module, "serial", fake)


def _with_serial_stub(monkeypatch) -> None:
    try:
        import serial  # noqa: F401
    except ImportError:  # pyserial is not needed here
        stub = types.SimpleNamespace(Serial=None, SerialException=OSError)
        monkeypatch.setitem(sys.modules, "serial", stub)


def test_a4_usb_console(monkeypatch) -> None:
    _with_serial_stub(monkeypatch)
    import a4_net_checks

    log = io.StringIO()
    monkeypatch.setattr(a4_net_checks, "LOG", log)

    def run(lines: list[str]) -> list[str]:
        _usb_port(monkeypatch, a4_net_checks, _chunks(_bytes(lines)))
        console = a4_net_checks.Console("A", "x", dtr=False)
        console.t.join(5.0)
        return console.since(0)

    assert run(OLD) == OLD
    log.seek(0)
    log.truncate()
    assert run(NEW_LINES) == OLD
    assert [x.split(" ", 2)[2] for x in log.getvalue().splitlines()] == NEW_LINES


def test_a4_kiss_console(monkeypatch) -> None:
    import a4_kiss_checks
    import mc_console

    raw: list[str] = []
    monkeypatch.setattr(a4_kiss_checks, "log", raw.append)

    def run(lines: list[str]) -> list[str]:
        class Console(FakeConsole):
            def connect(self) -> bytes:
                self.sock = Feed(_chunks(_bytes(lines)))
                return b""

        monkeypatch.setattr(mc_console, "Console", Console)
        node = a4_kiss_checks.Node("192.0.2.1", "DK5EN-90")
        node.th.join(5.0)
        return [line for _, line in node.lines]

    assert run(OLD) == OLD
    raw.clear()
    assert run(NEW_LINES) == OLD
    assert raw == [f"[DK5EN-90] {x}" for x in NEW_LINES]


def test_toggle_soak_session(tmp_path: Path, monkeypatch) -> None:
    _with_serial_stub(monkeypatch)
    import toggle_soak

    def run(lines: list[str], name: str) -> list[str]:
        pieces = _chunks(_bytes(lines))
        session = None

        class Port(Feed):
            def __init__(self) -> None:
                super().__init__(pieces)

            def open(self) -> None:
                pass

            def read(self, n: int) -> bytes:
                if not self.pieces:
                    time.sleep(0.01)
                    return b""
                return self.pieces.pop(0)

        fake = types.SimpleNamespace(Serial=Port, SerialException=OSError)
        monkeypatch.setattr(toggle_soak, "serial", fake)
        session = toggle_soak.Session("x", False, str(tmp_path / name))
        end = time.monotonic() + 5.0
        while pieces and time.monotonic() < end:
            time.sleep(0.01)
        time.sleep(0.05)
        session.stop.set()
        session.t.join(5.0)
        session.log.close()
        return session.lines

    assert run(OLD, "old.log") == OLD
    assert run(NEW_LINES, "new.log") == OLD
    assert _raw_of(tmp_path / "new.log", 2) == NEW_LINES


def test_dtr_replay_session(monkeypatch) -> None:
    _with_serial_stub(monkeypatch)
    import dtr_replay

    for lines in (OLD, NEW_LINES):
        session = dtr_replay.Session(lambda mode: None, lambda: 1.0)
        for chunk in _chunks(_bytes(lines)):
            session._feed(chunk)
        assert [line for _, line in session.lines] == OLD
        assert [line for _, line in session.raw] == lines
        session.reset_clock()
        assert session.lines == [] and session.raw == []


def test_au_gate_burst_log_is_raw_and_the_boot_marker_old(tmp_path: Path, monkeypatch) -> None:
    _with_serial_stub(monkeypatch)
    import au_gate_burst

    boot = ["[BOOT] RESET_REASON=3 (SW)"]
    new = [x.rstrip("\n") for x in convert_lines([x + "\n" for x in boot])]
    assert new[0].startswith("~1 ")
    translator = ClassicTranslator()
    old = [x.rstrip("\n") for line in new for x in translator.lines(line)]
    assert any(au_gate_burst.RE_BOOT.search(x) for x in old)
    assert not any(au_gate_burst.RE_BOOT.search(x) for x in new)


def test_clock_drift_live_read_and_boot_wait() -> None:
    import clock_drift as cd

    def run(lines: list[str]) -> tuple[list[str], list[str]]:
        now = [0.0]
        got: list[str] = []
        sent: list[str] = []
        pieces = _chunks(_bytes(lines), 16)

        class Port:
            in_waiting = 0

            def read(self, n: int) -> bytes:
                now[0] += 0.05
                return pieces.pop(0) if pieces else b""

            def write(self, data: bytes) -> int:
                sent.append(data.decode().strip())
                return len(data)

            def flush(self) -> None:
                pass

        sink = types.SimpleNamespace(line=lambda t, text: got.append(text))
        cd.run_live(
            sink,
            Port(),
            30.0,
            ["--clockstat"],
            [],
            threading.Event(),
            clock=lambda: now[0],
            boot_wait_s=20.0,
        )
        return got, sent

    boot = ["rst:0x1 (POWERON)", "CLIENT SETUP", "[BOOT];ready;ms;9000;ip;0;eth;0"]
    new = [x.rstrip("\n") for x in convert_lines([x + "\n" for x in boot])]
    assert "~1 " in new[-1]
    for lines in (boot, new):
        got, sent = run(lines)
        assert got == boot
        assert "".join(sent) == "--clockstat"  # sent only after the ready line was seen


def test_eth03_capture_joins_cut_lines_and_keeps_raw(monkeypatch) -> None:
    _with_serial_stub(monkeypatch)
    import eth03_probe

    for lines in (OLD, NEW_LINES):
        cap = eth03_probe.Capture("x")
        for piece in _cut_lines(_bytes(lines)):
            cap.feed(piece)
        assert [x for x, _ in cap.lines] == OLD
        assert [x for x, _ in cap.raw] == lines


def test_rm_strict_bench_drain(monkeypatch) -> None:
    _with_serial_stub(monkeypatch)
    import rm_strict_bench

    monkeypatch.setattr(rm_strict_bench, "time", _clock())

    class Port(Feed):
        in_waiting = 0

        def read(self, n: int) -> bytes:
            return self.pieces.pop(0) if self.pieces else b""

    for lines in (OLD, NEW_LINES):
        rm_strict_bench.RAW.clear()
        port = Port(_chunks(_bytes(lines), 100))
        sink: list[str] = []
        assert rm_strict_bench.drain(port, 200.0, sink, "[BOOT];ready")
        assert sink[0] == OLD[0] and rm_strict_bench.RAW[0] == lines[0]


def test_web_stall_console(monkeypatch) -> None:
    import web_stall_client

    for lines in (OLD, NEW_LINES):
        console = web_stall_client.Console("192.0.2.1")
        console._sock = Feed(_chunks(_bytes(lines)))
        console._rx(b"")
        assert console.snapshot() == OLD


def test_tdeck_cdc_portopen_markers_see_new_boot_lines(monkeypatch) -> None:
    _with_serial_stub(monkeypatch)
    import tdeck_cdc_portopen as portopen

    boot = [
        "[BOOT] RESET_REASON=4 (PANIC)",
        "[BOOT];init;sd;0;touch;1;touch_tries;1;kb;0;psram_buf;1;t_ms;100",
    ]
    new = [x.rstrip("\n") for x in convert_lines([x + "\n" for x in boot])]
    assert all(x.startswith("~1 ") for x in new)
    for lines in (boot, new):
        seen = classic_view(_bytes(lines)).decode()
        assert "RESET_REASON=4" in portopen.hits(seen, portopen.CRASH_MARKERS)
        assert {"[BOOT];init;sd;0;", ";kb;0;"} <= set(
            portopen.hits(seen, portopen.SECONDARY_MARKERS)
        )


def test_tdeck_injected_key_markers_do_not_need_the_key_code() -> None:
    import tdeck_harness as th

    [new] = ClassicTranslator().lines("~1 12.000 1 D ui.key src=inject")
    for pattern, old in (
        (th.KEY_SYMK_PATTERN, "[KEY];27;ms;12000;src;inject"),
        (th.KEY_X_PATTERN, "[KEY];78;ms;12000;src;inject"),
    ):
        assert re.search(pattern, old) and re.search(pattern, new.rstrip("\n"))
    assert not re.search(th.KEY_SYMK_PATTERN, "[KEY];78;ms;12000;src;inject")


def test_gwrun_reads_new_lines_in_the_old_form(tmp_path: Path) -> None:
    sys.path.insert(0, str(TOOLS / "bench" / "gwbench"))
    import gwrun

    node = gwrun.Node("DK5EN-90", "192.0.2.1", "fleet")
    node.log = str(tmp_path / "node.log")
    Path(node.log).write_bytes(_bytes(NEW_LINES))
    assert node.text().replace("\r", "").splitlines() == OLD
