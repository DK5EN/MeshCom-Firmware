"""LOG-FORMAT-01: every connected tool says the same from a new-format recording as from the old one.

Each case runs a tool on an old recording and on the same recording converted by
tools/meshlog/writer.py, from two folders with identical file names. Only the second in the
node time may differ (the converter estimates the uptime).
"""

from __future__ import annotations

import re
import subprocess
import sys
from collections.abc import Callable
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
TOOLS = ROOT / "tools"
sys.path.insert(0, str(ROOT))

from tools.meshlog import open_classic  # noqa: E402
from tools.meshlog.writer import convert, convert_lines  # noqa: E402

DATA = TOOLS / "testdata"
FRAME = "x{id} H03 S0 T1 M00 DK5EN-91,DK5EN-92>*!4800.00N/01100.00E-Test HW:03 MOD:8/8 FCS:1A2B FW:35:t LH:05"


def _testdata(name: str) -> Callable[[], str]:
    """A testdata file; its blank `[HEAP]` lines in the `--debug csv` form, because the new
    format does not say which of the two a line had and the translation writes that one."""

    def read() -> str:
        text = (DATA / name).read_text(errors="replace")
        return BLANK_HEAP.sub(lambda m: "[HEAP];" + ";".join(m[1].split()), text)

    return read


def _handwritten() -> str:
    """One boot of a node, two-space host stamps as tools/meshlogger.py writes them."""
    body = [
        "CLIENT SETUP",
        "{t} [LOG] STAT util=6 rx=160 tx=42 newid=10 dup=5 err=0 txn=5 txfail=0 ringmax=3/20"
        " drop=0/0/0/0/0 mh=5 heap=140460 trk=900/11 fw=35t/20260912 up=14400 t=14400165",
        "{t} MH-LoRa 064 ! " + FRAME.format(id="E9F11101"),
        "{t} MH-LoRa 064 ! " + FRAME.format(id="E9F11102"),
        "{t} RX-LoRa2 064 ! " + FRAME.format(id="E9F11102"),
        "{t} TX-LoRa  064 ! " + FRAME.format(id="E9F11103"),
        "[NBR]|SNAP|100|DK5EN-90|2|1",
        "[NBR]|ME|238|DK5EN-91|P|-121|5|-10",
        "[NBR]|ED|240|DK5EN-92|DK5EN-91|P",
        "[NBR]|POS|300|DK5EN-91|48.00000|11.50000|1|43",
        "[NBR]|DROP|317|RPT|DK5EN-93",
        "[MC-DBG] RX_DEDUP_NEW msg_id=E9F11101",
        "[MC-DBG] RX_DEDUP_DUP msg_id=E9F11102 slot=3",
        "[MC-DBG] RX_DEDUP_ADD msg_id=E9F11101 srv=0 slot=4/100",
        "[GW];keep;tx;ok;1;ms;1000",
        "[MC-DBG] CHANNEL_UTIL rx=10ms tx=20ms util=3%",
        "[LOG] ERR rssi=-120 snr=-12",
        "[INSTR-HEAP] up_s 60 ifree 150000 imin 120000 iblk 90000",
        "[INSTR-HEAP] up_s 120 ifree 140000 imin 110000 iblk 80000",
    ]
    out = []
    for i, line in enumerate(body):
        clock = f"00:{i // 4:02d}:{i * 7 % 60:02d}"
        out.append(f"2026-09-24 {clock}.100  {line.format(t=clock)}\n")
    return "".join(out)


BLANK_HEAP = re.compile(r"\[HEAP\] (\d\d:\d\d:\d\d \d+ \d+ \d+ \(\w+\))")
SAMPLES: dict[str, Callable[[], str]] = {
    "hand": _handwritten,
    "nbr": _testdata("nbr/nbr_sample_24h.log"),
    "nbr_w5": _testdata("nbr/nbr_sample_w5.log"),
    "berg": _testdata("berglog_sample_a.txt"),
    "setlog": _testdata("berglog_sample_setlog_a.txt"),
    "analyse": _testdata("loganalyse_440a_sample.txt"),
    "gps": _testdata("gpsdebug_sample.txt"),
}

NODE_TIME = re.compile(r"(?<![\d.:-])(?<!\d\d-\d\d )\b\d\d:\d\d:\d\d\b(?![.\d])")


def _run(folder: Path, script: str, *args: str) -> str:
    run = subprocess.run(
        [sys.executable, str(TOOLS / script), *args], cwd=folder, capture_output=True, check=False
    )
    text = (run.stdout + run.stderr).decode("utf-8", "replace")
    assert "Traceback" not in text, text
    made = sorted(p for p in (folder / "out").rglob("*") if p.is_file())
    return "\n".join(
        [f"rc={run.returncode}", text]
        + [f"--- {p.relative_to(folder)}\n{p.read_text(errors='replace')}" for p in made]
    )


def _python(folder: Path, code: str) -> str:
    """For readers without a command line of their own."""
    head = f"import sys; sys.path.insert(0, {str(TOOLS)!r}); from pathlib import Path\n"
    run = subprocess.run(
        [sys.executable, "-c", head + code], cwd=folder, capture_output=True, check=False
    )
    assert run.returncode == 0, run.stderr.decode("utf-8", "replace")
    return run.stdout.decode("utf-8", "replace")


def _script(script: str, *args: str) -> Callable[[Path], str]:
    return lambda folder: _run(folder, script, *args)


def _code(code: str) -> Callable[[Path], str]:
    return lambda folder: _python(folder, code)


SOAKSTATUS = (
    "soakstatus.py",
    "--since=2026-01-01 00:00",
    "--until=2027-01-01 00:00",
    "--dk1-dir=none",
    "--dk98-dir=.",
    "--soak-log=none.txt",
    "--json=out/r.json",
)

CASES: dict[str, tuple[Callable[[Path], str], tuple[str, ...]]] = {
    "berglog": (
        _script("berglog.py", "node.log", "--out", "out"),
        ("hand", "berg", "setlog", "nbr"),
    ),
    "soakstatus": (_script(*SOAKSTATUS), ("hand", "analyse")),
    "nbrlog": (_script("nbrlog.py", "node.log", "--json", "out/r.json"), ("hand", "nbr", "nbr_w5")),
    "serial_monitor": (
        _script("serial_monitor.py", "--replay", "node.log", "--speed", "0"),
        ("hand", "analyse"),
    ),
    "logharvest": (
        _script("logharvest.py", "node.log", "--fuzz-out", "out/f", "--vec-out", "out/v"),
        ("hand", "analyse"),
    ),
    "traceharvest": (_script("traceharvest.py", "node.log", "--out", "out"), ("hand", "analyse")),
    "nbr_replay_extract": (
        _script("nbr_replay_extract.py", "--input", "node.log", "--output", "out/x.txt"),
        ("hand", "nbr"),
    ),
    # not nbr_sample_24h: nbrsnap stops with an IndexError on its old ROW layout
    "nbrsnap": (_script("nbrsnap.py", "node.log", "--own", "DK5EN-90"), ("hand", "nbr_w5")),
    "nbrhopcheck": (_script("nbrhopcheck.py", "node.log"), ("hand", "nbr")),
    "nbrrelay": (_script("nbrrelay.py", "node.log", "--own", "DK5EN-90"), ("hand", "nbr")),
    "topo_shadow_extract": (
        _script("topo_shadow_extract.py", "--input", "node.log", "--output", "out/x.txt"),
        ("hand", "nbr"),
    ),
    "reclaim_eval": (_script("reclaim_eval.py", "node.log"), ("hand", "analyse")),
    "lora_corpus": (
        _code(
            "from lora_corpus.cli import run\n"
            "s = run([Path('node.log').resolve()], True).summary(); s.pop('meta'); print(s)"
        ),
        ("hand", "analyse"),
    ),
    "gwanalyze": (
        _code(
            "sys.path.insert(0, sys.path[0] + '/bench/gwbench'); import datetime, gwanalyze\n"
            "for e in gwanalyze.parse_log('node.log', 'DK5EN-90', datetime.date(2026, 9, 24)):"
            " print(e)"
        ),
        ("hand", "analyse"),
    ),
    "logreport": (
        _code(
            "sys.path.insert(0, sys.path[0] + '/logreport'); import run\n"
            "for p in run.normalize(Path('.'), Path('out'), {}): sys.stdout.write(p.read_text())"
        ),
        ("hand", "analyse"),
    ),
    # recording readers among the bench tools
    "heaptimeline": (
        _code(
            "sys.path.insert(0, sys.path[0] + '/bench'); import heaptimeline as h\n"
            "print(h.parse_logs([Path('node.log')]))"
        ),
        ("hand", "analyse"),
    ),
    "gpsdebug_scan": (_script("bench/gpsdebug_scan.py", "node.log"), ("gps",)),
}


def _normalise(text: str, folder: Path) -> str:
    text = NODE_TIME.sub("T", text).replace(str(folder), "DIR")
    # the nRF52 form `HH:MM:SS;[HEAP];...` comes back in the ESP32 form
    return text.replace("T;[HEAP];", "[HEAP];T;")


PARAMS = [(tool, sample) for tool, (_, samples) in CASES.items() for sample in samples]


@pytest.mark.parametrize(("tool", "sample"), PARAMS, ids=[f"{t}-{s}" for t, s in PARAMS])
def test_tool_reports_the_same_from_the_new_format(tool: str, sample: str, tmp_path: Path) -> None:
    old, new = tmp_path / "old", tmp_path / "new"
    for folder in (old, new):
        (folder / "out").mkdir(parents=True)
    (old / "node.log").write_text(SAMPLES[sample](), encoding="utf-8")
    convert(old / "node.log", new / "node.log")
    assert "~1 " in (new / "node.log").read_text(errors="replace")

    run = CASES[tool][0]
    assert _normalise(run(new), new) == _normalise(run(old), old)


def test_gwbench_capture_stamp_is_translated(tmp_path: Path) -> None:
    line = "12:00:01 ~1 5.000 1 I rx.dedup what=new msg=E9F11101\n"
    (tmp_path / "node.log").write_text(line, encoding="utf-8")
    (tmp_path / "out").mkdir()
    assert "RX_DEDUP_NEW" in CASES["gwanalyze"][0](tmp_path)


#: two lines the translation once worded differently (`[WIFI];stall`, the csv form of the gap)
STALL_MARKS = ("[ETH];stall;", "[INSTR-LOOP] gap ms ")


def test_stall_lines_come_back_as_they_were(tmp_path: Path) -> None:
    old, new = tmp_path / "old.log", tmp_path / "new.log"
    lines = _testdata("berglog_sample_a.txt")().splitlines(keepends=True)
    kept = [x for x in lines if any(m in x for m in STALL_MARKS)]
    assert all(any(m in x for x in kept) for m in STALL_MARKS)
    old.write_text("".join(kept))
    convert(old, new)
    assert "~1 " in new.read_text()
    with open_classic(new) as fh:
        assert "".join(fh) == old.read_text()


# ---------------------------------------------------------------- the other file readers


def _both(tmp_path: Path, rows: list[tuple[str, str]]) -> tuple[Path, Path]:
    """Two folders with `node.log` from (recorder stamp, node line): as recorded from today's
    firmware and from one that writes the new format."""
    old, new = tmp_path / "old", tmp_path / "new"
    converted = [
        x for x in convert_lines(body + "\n" for _, body in rows) if " sys.clock " not in x
    ]
    assert len(converted) == len(rows) and any(x.startswith("~1 ") for x in converted)
    for folder, bodies in ((old, [body + "\n" for _, body in rows]), (new, converted)):
        (folder / "out").mkdir(parents=True)
        text = "".join(stamp + body.rstrip("\n") + "\n" for (stamp, _), body in zip(rows, bodies))
        (folder / "node.log").write_text(text, encoding="utf-8")
    return old, new


def test_clock_drift_replay(tmp_path: Path) -> None:
    rows = [
        (
            f"{1_800_000_000 + 60 * i}.000  ",
            f"[CLOCK];stat;epoch;{1_800_000_000 + 61 * i};ms;1000;ticks;60;late_sum_ms;5;"
            "late_max_ms;3;lost_ms;0;src;NTP",
        )
        for i in range(5)
    ]
    jump = "[CLOCK];set;src;CET;old;1799999940;new;1800000001;delta_ms;61000"
    rows.append(("1800000300.000  ", jump))
    old, new = _both(tmp_path, rows)

    def run(folder: Path) -> str:
        out = _run(folder, "bench/clock_drift.py", "--replay", "n1=node.log", "--out", "out")
        return re.sub(r"clock-n1-\d{8}-\d{6}", "clock-n1-T", out)

    said = run(old)
    assert "stats=5" in said and "sets=1" in said
    assert run(new) == said


def test_heaptrace(tmp_path: Path) -> None:
    bodies = [
        "[INIT]...CLIENT STARTED",
        "[HT];m;1;a;ifree;1000;iblk;1;drops;0",
        "[HT];a;2;3fc00000;64;loop;40001000;40002000;40003000",
        "[MC-DBG] RX_DEDUP_NEW msg_id=E9F11101",
        "[HT];m;3;b;ifree;900;iblk;1;drops;0",
    ]
    old, new = _both(tmp_path, [(f"2026-09-24 00:00:0{i}.000  ", x) for i, x in enumerate(bodies)])
    args = ("bench/heaptrace.py", "node.log", "--json", "out/r.json")
    said = _run(old, *args)
    assert said.startswith("rc=0") and "900" in said
    assert _run(new, *args) == said


def test_own_echo_offline_reader(tmp_path: Path) -> None:
    packet = (
        "064 : x0000000A H02 S0 T1 M00 DK5EN-90>DK5EN-92:hi{1 HW:03 MOD:8/8 FCS:1A2B FW:35:t LH:05"
    )
    rows = [
        "00:00:01 >>> ::{DK5EN-92}EC a 1/1 000001",
        f"00:00:02 NEW-TXT {packet}",
        "00:00:02 [MC-DBG] RING_WRITE slot=1 type=3A status=01 len=64 msg_id=0000000A queued=1/1 src=udp",
        f"00:00:03 TX-LoRa  {packet}",
        "00:00:04 [MC-DBG] RING_TX_READ slot=1 prio=3 type=3A status=01 len=64 msg_id=0000000A retry=0"
        " queued=1/20 lat=55ms",
        "00:00:05 [RETX] echo on READY slot, released retid:1",
    ]
    # gwrx_bench.Node's log: its own stamp in front of each line
    old, new = _both(tmp_path, [(x[:9], x[9:]) for x in rows])
    code = (
        "sys.path.insert(0, sys.path[0] + '/bench'); import own_echo_bench as b\n"
        "n = b.NodeEvents(b.read_log_lines(Path('node.log')))\n"
        "print({k: v for k, v in vars(n).items() if isinstance(v, dict)})"
    )
    said = NODE_TIME.sub("T", _python(old, code))
    assert said.count("0000000A") >= 3
    assert NODE_TIME.sub("T", _python(new, code)) == said


def test_syncword_passive_compare(tmp_path: Path) -> None:
    body = (
        "[LOG] 049 ! x0000000{i} H04 S0 T0 M00 OE1ABC-3>*!x HW:09"
        " MOD:8/8 FCS:0000 FW:40:a LH:89 RSSI:-1{i}0 SNR:-{i} DUP:n OWN:- t=1"
    )
    stamp = "2026-09-24 16:00:0{i}.000  "
    old, new = _both(tmp_path, [(stamp.format(i=i), body.format(i=i)) for i in (1, 2)])
    args = ["compare", "--rak", "node.log", "--ref", "node.log", "--start", "0", "--end", "4e9"]
    said = _run(old, "bench/syncword_passive.py", *args)
    assert said.startswith("rc=0") and "| 2 |" in said
    assert _run(new, "bench/syncword_passive.py", *args) == said


# ---------------------------------------------------------------- the ';' form of [HEAP]

ESP32_HEAP = "[HEAP] 00:00:01 182340 180000 110580 (mon)"
NRF52_HEAP = "00:00:01;[HEAP];182340;180000;110580;(mon)"
TRANSLATED_HEAP = "[HEAP];00:00:01;182340;180000;110580;(mon)"


@pytest.mark.parametrize("line", [ESP32_HEAP, NRF52_HEAP, TRANSLATED_HEAP])
def test_heap_readers_take_every_form(line: str) -> None:
    sys.path.insert(0, str(TOOLS))
    import berglog
    import reclaim_eval

    assert reclaim_eval.HEAP_RE.match("2026-09-24 00:00:01.000  " + line)["heap"] == "182340"
    got = berglog.RE_HEAP.match(line)
    assert got and got.group("a", "b", "c") == ("182340", "180000", "110580")
