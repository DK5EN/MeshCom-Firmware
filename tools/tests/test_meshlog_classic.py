"""tools/meshlog/classic.py: `~1` lines translated back into old lines (LOG-FORMAT-01 wave 1b)."""

from __future__ import annotations

import gzip
import io
import re
import subprocess
import sys
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))

from tools.meshlog import classic_lines, format_line, open_classic, parse_line  # noqa: E402
from tools.meshlog.reader import _split_pattern, load_patterns  # noqa: E402
from tools.meshlog.writer import convert, convert_lines  # noqa: E402

TESTDATA = sorted((ROOT / "tools" / "testdata").glob("loganalyse_*.txt"))
HOST = "2026-09-24 00:00:09.322  "

SAMPLES = {
    "int": "12",
    "num": "4.5",
    "hex": "0A1B",
    "char": "a",
    "byte": "3A",
    "x2": "0F",
    "dump": "0A 1B",
    "slug": "SX1262 V3",
    "cdate": "Jan  5 2026",
    None: "w",
}


def _sample(pattern: str) -> str:
    out = []
    for lit, name, kind in _split_pattern(pattern):
        out.append(lit + (SAMPLES[kind] if name else ""))
    return "".join(out)


def _converted(text: str) -> list[str]:
    """The new lines writer.py makes of one old line."""
    return [line + "\n" for line in convert_lines([text + "\n"])]


def _translate(lines: list[str], dropped: Counter[str] | None = None) -> list[str]:
    return list(classic_lines(lines, dropped))


ROWS = [p for p in load_patterns() if p.regex is not None]


@pytest.mark.parametrize("pat", ROWS, ids=lambda p: f"{p.event}:{p.pattern[:40]}")
def test_every_row_survives_the_round_trip(pat) -> None:
    text = "12:34:56 " + _sample(pat.pattern)
    first = parse_line(text)
    assert first.event, text
    dropped: Counter[str] = Counter()
    back = _translate(_converted(HOST + text), dropped)
    assert not dropped and len(back) == 1, (dropped, back)
    again = parse_line(back[0])
    assert (again.event, again.values) == (first.event, first.values), back[0]
    assert back[0].startswith(HOST)


PACKET = "064 ! xE9F11102 H02 S0 T1 M00 DK5EN-91,DK5EN-92>*!4800.00N-Test HW:03 MOD:8/8"
TRAILER = " FCS:101D FW:35:t LH:AB"
TAIL = " RSSI:-121 SNR:-10 DUP:n OWN:- t=14320060"


@pytest.mark.parametrize(
    "text",
    [
        "00:00:08 [LOG] " + PACKET + TRAILER + TAIL,
        "00:00:08 MH-LoRa " + PACKET + TRAILER,
        "00:00:08 RX-LoRa2 " + PACKET + " FCS:101D FW:35:  LH:AB",
        "00:00:08 TX-LoRa  " + PACKET + TRAILER,
        "00:00:08 TX-Lora  007 A x0A0B0C0D H05 01",
        "00:00:08 RX-UDP  " + PACKET + TRAILER,
        "00:00:08 TX-UDP   " + PACKET + TRAILER,
        "00:00:08 NEW-TXT " + PACKET + TRAILER,
        "00:00:08 KISS-POS " + PACKET + TRAILER,
        "00:00:08 [LOG] 012 A x0A0B0C0D H05 x01020304 01 00" + TAIL,
        "[NBR]|ME|238|DK5EN-91|P|-121|5|-10",
        "[NBR]|ME|238|DK5EN-91|P|-121|5",
        "[NBR]|POS|3|DK5EN-91|48.00000|11.50000|1|43",
        "[NBR]|DROP|317|RPT|DK5EN-93",
        "[NBR]|RPTTX|300|58|R5;N5;DK5EN-92,7;",
        "[NBR]|NEED|136|1A2B3C4D|T|B|00000002|00000000|1",
    ],
)
def test_coded_lines_come_back_byte_for_byte(text: str) -> None:
    new = _converted(HOST + text)
    assert any("~1 " in line for line in new)
    assert _translate(new) == [HOST + text + "\n"]


def test_node_time_from_clock_and_uptime_and_reboot() -> None:
    lines = [
        "~1 10.000 1 I sys.clock time=2026-09-24T23:59:50\n",
        '~1 25.500 2 I tx.start kind=aprs text="x"\n',
        '~1 1.000 0 I tx.start kind=aprs text="y"\r\n',
    ]
    assert _translate(lines) == ["00:00:05 TX-APRS:x\n", "00:00:01 TX-APRS:y\r\n"]


def test_events_without_old_line_are_counted_and_the_rest_passes() -> None:
    lines = [
        "~1 1.000 1 I sys.clock time=10:00:00\n",
        "~1 1.001 2 I no.such a=1\n",
        "~1 1.002 3 I rx.pkt via=ack_hash hash=12\n",
        "~2 1.000 1 I x.y\n",
        "~1 1.003 4 I gw.rx kind\n",  # cut
        "~1 1.0",
    ]
    dropped: Counter[str] = Counter()
    assert _translate(lines, dropped) == lines[3:]
    assert dropped == {"no.such": 1, "rx.pkt": 1}


OLD_BYTES = (
    b"\xef\xbb\xbf00:00:08 [LOG] x\r\n\xff\xfe odd \x00 bytes ~1 inside\n\rlone\r"
    b"[GW];keep;tx;ok;1;ms;5\n--help\n   \nno newline at the end"
)


def _cli(args: list[str], data: bytes | None = None) -> subprocess.CompletedProcess[bytes]:
    return subprocess.run(
        [sys.executable, "-m", "tools.meshlog", "classic", *args],
        input=data,
        capture_output=True,
        cwd=ROOT,
        check=True,
    )


def test_cli_without_new_lines_is_byte_identical(tmp_path: Path) -> None:
    plain = tmp_path / "a.log"
    plain.write_bytes(OLD_BYTES)
    packed = tmp_path / "a.log.gz"
    packed.write_bytes(gzip.compress(OLD_BYTES))
    for run in (_cli([], OLD_BYTES), _cli([str(plain)]), _cli([str(packed)])):
        assert run.stdout == OLD_BYTES
        assert run.stderr == b""


def test_cli_mixed_file_and_dropped_count() -> None:
    data = OLD_BYTES + b'\n~1 2.000 1 I tx.start kind=aprs text="\xff"\r\n~1 2.0 1\n'
    data += b"~1 2.000 2 I no.such\n"
    run = _cli(["-"], data)
    assert run.stdout == OLD_BYTES + b"\n00:00:02 TX-APRS:\xff\r\n~1 2.0 1\n"
    assert b"1 events without an old line (no.such 1)" in run.stderr


@pytest.mark.parametrize("suffix", [".log", ".log.gz"])
def test_open_classic_decodes_like_open(tmp_path: Path, suffix: str) -> None:
    path = tmp_path / f"a{suffix}"
    data = OLD_BYTES + b'\n~1 2.000 1 I tx.start kind=aprs text="\xff"\n'
    path.write_bytes(gzip.compress(data) if suffix.endswith("gz") else data)
    expected = io.TextIOWrapper(io.BytesIO(OLD_BYTES + b"\n"), "utf-8", "replace").readlines()
    with open_classic(path) as fh:
        assert list(fh) == [*expected, "00:00:02 TX-APRS:\ufffd\n"]


# ---------------------------------------------------------------- loganalyse.sh, end to end


def _normalise(text: str) -> str:
    """The differences a converted and translated recording is allowed to have.

    The new format does not say whether `--debug csv` was on (';' or blanks), carries tabs and
    "%%" of older firmware as their current form, and the converter sets `sys.clock` only when
    the clock moved by more than 2 s, so node times may be off by that much.
    """
    out = []
    for line in text.splitlines():
        line = re.sub(r"\b\d\d:\d\d:\d\d\b(?![.\d])", "T", line)
        line = line.replace(";", " ").replace("%%", "%").replace("\t", " ")
        line = re.sub(r"  +", " ", line).rstrip()
        # nRF52 `HH:MM:SS [HEAP] ...` comes back in the ESP32 form `[HEAP] HH:MM:SS ...`
        out.append(line.replace("T [HEAP] ", "[HEAP] T "))
    return "\n".join(out)


def _prepare(data: bytes) -> bytes:
    """Two log lines glued into one by the firmware: the second one does not survive the
    conversion (the `{*}` of `[WIFI]...Wait connect` swallows it), so split them first."""
    return data.replace(b"[WIFI]...Wait connect .[MC-DBG]", b"[WIFI]...Wait connect\n[MC-DBG]")


def _report(folder: Path) -> str:
    run = subprocess.run(
        ["bash", str(ROOT / "tools" / "loganalyse.sh"), "log.txt"],
        cwd=folder,  # the same relative name, so the report's file name is the same
        capture_output=True,
        check=True,
    )
    return run.stdout.decode("utf-8", "replace")


def _both_reports(args: tuple[Path, Path]) -> tuple[str, str, str]:
    source, tmp = args
    old, new = tmp / source.stem / "old", tmp / source.stem / "new"
    old.mkdir(parents=True)
    new.mkdir()
    (old / "log.txt").write_bytes(_prepare(source.read_bytes()))
    convert(old / "log.txt", new / "log.txt")  # loganalyse.sh translates it itself
    return source.name, _report(old), _report(new)


def test_loganalyse_reports_the_same_from_the_new_format(tmp_path: Path) -> None:
    assert TESTDATA
    with ThreadPoolExecutor(8) as pool:
        results = list(pool.map(_both_reports, [(f, tmp_path) for f in TESTDATA]))
    for name, old, new in results:
        assert _normalise(new) == _normalise(old), name


def test_format_line_marker_is_what_loganalyse_looks_for() -> None:
    script = (ROOT / "tools" / "loganalyse.sh").read_text(encoding="utf-8")
    marker = re.search(r"grep -qE '([^']*~1[^']*)'", script)
    assert marker
    line = format_line("gw.rx", {"kind": "BEAT"}, 3.0, 1)
    for text in (line, HOST + line, "[1.2h.3m.4s.5] " + line, "2026-09-24T00:00:00Z " + line):
        assert re.search(marker[1].replace("[] Z0-9]", r"[\] Z0-9]"), text), text
