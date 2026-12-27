"""tools/meshlog: both log formats read into the same events (LOG-FORMAT-01 wave 1)."""

from __future__ import annotations

import csv
import gzip
import re
import sys
import time
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))

from tools.meshlog import convert, format_line, parse_line, read_log  # noqa: E402
from tools.meshlog.__main__ import main  # noqa: E402
from tools.meshlog.reader import (  # noqa: E402
    EVENTS,
    NBR_FIELDS,
    OldPattern,
    convert_value,
    load_patterns,
)

TESTDATA = ROOT / "tools" / "testdata"
HOST = "2026-09-24 00:00:09.322  "
PACKET = (
    "064 ! xE9F11102 H02 S0 T1 M00 DK5EN-91,DK5EN-92>*!4800.00N\\01100.00E-Test HW:43 "
    "MOD:8/8 FCS:101D FW:35:t LH:AB"
)
TAIL = " RSSI:-121 SNR:-10 DUP:n OWN:- t=14320060"

AWKWARD = {
    "text": [
        'say "hi" \\ back\\x41',
        "tab\there\x00\x1b\x7f",
        "Grüße aus München € 𝄞",
        "",
        '"',
        "a=b c=d",
        "trailing blank ",
        "\\",
    ],
    "word": ["DK5EN-90", "has space", "", 'mid"quote', '"lead', "back\\slash", "ü", "a=b"],
    "int": [0, -1, 4294967295],
    "float": [0.0, -12.5, 3, -9, 1e-07],
    "hex": ["E9F11102", "02"],
    "list": [["DK5EN-1", "DK5EN-2"], ["DK5EN-1"], []],
}


@pytest.mark.parametrize("event", sorted(EVENTS))
def test_round_trip(event: str) -> None:
    spec = EVENTS[event].values
    rounds = max((len(AWKWARD[t]) for t in spec.values()), default=1)
    for i in range(rounds):
        # one awkward value at a time may need quoting; every name gets its turn
        for target in spec or [None]:
            values = {}
            for name, kind in spec.items():
                pool = AWKWARD[kind]
                value = pool[i % len(pool)]
                if name != target and kind in ("word", "text"):
                    value = "x"
                values[name] = value
            line = parse_line(HOST + format_line(event, values, 3812.407, 70000))
            assert (line.format, line.broken, line.event) == ("new", False, event), line.raw
            assert (line.number, line.uptime, line.level) == (4464, 3812.407, EVENTS[event].level)
            assert line.values == values, line.raw
            assert "\n" not in line.raw


def test_events_cover_exactly_the_sorting_list() -> None:
    with open(ROOT / "docs" / "log-format-sorting.tsv", encoding="utf-8") as fh:
        rows = list(csv.DictReader(fh, delimiter="\t", quoting=csv.QUOTE_NONE))
    wanted = {r["new_event"] for r in rows if r["verdict"] in ("keep", "merge")}
    # events the sorting list (the old lines) does not have; disp.rotate came with upstream #1458,
    # radio.osc* with the oscillator detection (EORA-TX-01)
    new = {"sys.clock", "tx.pkt", "rx.debug", "tx.debug", "disp.rotate"}
    new |= {"radio.osc", "radio.osc_fail", "radio.osc_tx"}
    assert set(EVENTS) == wanted | new
    for event in EVENTS.values():
        assert event.level in ("E", "W", "I", "D")
        assert event.meaning.endswith(".")
        assert "text" not in list(event.values)[:-1], event.name


def test_patterns_use_only_listed_names() -> None:
    for pat in load_patterns():
        assert pat.event in EVENTS, pat.pattern
        names = set(pat.fixed) | set(pat.regex.groupindex if pat.regex else ())
        # the millis stamp of the old lines is the uptime in the new format
        assert names <= set(EVENTS[pat.event].values) | {"ms"}, pat.pattern


def test_packet_line_keeps_every_field() -> None:
    line = parse_line(f"{HOST}00:00:08 [LOG] {PACKET}{TAIL}")
    assert (line.format, line.event, line.broken, line.node_time) == (
        "old",
        "rx.pkt",
        False,
        "00:00:08",
    )
    assert line.values == {
        "via": "log",
        "len": 64,
        "type": "!",
        "msg": "E9F11102",
        "hop": "02",
        "srv": 0,
        "track": 1,
        "mesh": "00",
        "src": "DK5EN-91",
        "path": ["DK5EN-92"],
        "dst": "*",
        "text": "4800.00N\\01100.00E-Test",
        "hw": 43,
        "mod": "8/8",
        "fcs": "101D",
        "fw": 35,
        "fwsub": "t",
        "lh": "AB",
        "rssi": -121,
        "snr": -10,
        "dupflag": "n",
        "own": "-",
        "ms": 14320060,
    }
    assert line.host_time is not None and line.host_time.microsecond == 322000


@pytest.mark.parametrize(
    ("text", "event", "values"),
    [
        ("00:00:08 MH-LoRa: " + PACKET, "rx.pkt", {"via": "mh", "lh": "AB"}),
        (
            "21:27:40 [LOG] 007 A x0A0B0C0D H05 01",
            "rx.pkt",
            {"len": 7, "msg": "0A0B0C0D", "flags": "01"},
        ),
        (
            "21:27:40 RX-LoRa2 012 A x0A0B0C0D H05 x01020304 01 00",
            "rx.pkt",
            {"ack": "01020304", "flags": "01", "flags2": "00"},
        ),
        (
            "21:27:40 MH-LoRa: 41 0A0B0C0D 05 01020304 01 00",
            "rx.pkt",
            {"type": "A", "ack": "01020304", "len": 12},
        ),
        ("[NBR]|ME|238|DK5EN-91|P|-121|5|-10", "nbr.rec", {"kind": "ME", "snr": -10, "cnt": 5}),
        ("[NBR]|ME|238|DK5EN-91|P|-121|5", "nbr.rec", {"kind": "ME", "cnt": 5}),
        (
            "[NBR]|NEED|136|1A2B3C4D|T|B|00000002|00000000|1",
            "nbr.rec",
            {"msg": "1A2B3C4D", "need": "00000002", "slot": 1},
        ),
        ("[NBR]|DROP|317|RPT|DK5EN-93", "nbr.rec", {"why": "RPT", "src": "DK5EN-93"}),
        (
            "[NBR]|RPTTX|300|58|R5;N5;DK5EN-92,7;",
            "nbr.rec",
            {"len": 58, "text": "R5;N5;DK5EN-92,7;"},
        ),
        (
            "00:00:08 [LOG] RLY x0A0B0C0D : H02 q=tx prio=3 slot=1",
            "relay.queue",
            {"res": "tx", "slot": 1},
        ),
        (
            "[LOG] TX x0A0B0C0D : H02 prio=1 src=o wait=10 q=1 cad=0 len=40 t=99",
            "tx.start",
            {"src": "o", "cad": 0},
        ),
        ("[LOG] ERR rssi=-118 snr=-9 len=61 ferr=-24 t=5", "rx.drop", {"why": "crc", "len": 61}),
        ("[LOG] GWU x0A0B0C0D ! H02 t=14320105", "gw.pkt", {"dir": "up"}),
        ("[MC-DBG] RX_DEDUP_NEW msg_id=0A0B0C0D", "rx.dedup", {"msg": "0A0B0C0D"}),
        ("[MC-DBG] RX_RESTART src=timeout state=0", "radio.state", {"rc": 0, "why": "timeout"}),
        ("[MC-SM] IDLE -> RX_LISTEN rc=0", "radio.state", {"from": "IDLE", "to": "RX_LISTEN"}),
        ("[GW];keep;tx;ok;1;ms;14313895", "gw.keep", {"ms": 14313895}),
        ("[GW] keep tx ok 1 ms 14313895", "gw.keep", {"ms": 14313895}),
        (
            "[LoRa]...Received packet: RSSI:\t\t-121 dBm / SNR:\t\t-10 dB / Frequency error:\t-8.5 Hz",
            "rx.done",
            {"rssi": -121, "snr": -10, "ferr": -8.5},
        ),
        ("[HEAP];100;90;80;(mon)", "sys.heap", {"free": 100, "tag": "mon"}),
        ("00:00:08;[HEAP];100;90;80;(init)", "sys.heap", {"max_alloc": 80, "tag": "init"}),
        ("17:54:36[ACK-MSGID] ack_msg_id:0A0B0C0D", "msg.ack", {"msg": "0A0B0C0D"}),
        (
            "[RETX] server ACK for retid:3 stop retransmit msg-id:0A0B0C0D",
            "ring.stop",
            {"slot": 3},
        ),
        ("[INSTR-LOOP] gap ms 120 in web section_ms 100 sections_ms 110", "instr.loop_gap", {}),
        ("[MC-TEST] RX_FRAME len=4 rssi=-90 snr=5 hex=DEADBEEF", "instr.frame", {"len": 4}),
        ("  tx: p1=0 p2=1 p3=0 p4=0 p5=0 preempt=0", "ring.stat", {"kind": "tx"}),
    ],
)
def test_old_families(text: str, event: str, values: dict) -> None:
    for line in (parse_line(text), parse_line(HOST + text)):
        assert (line.format, line.event, line.broken) == ("old", event, False), line
        assert {k: line.values.get(k) for k in values} == values, line.values


@pytest.mark.parametrize(
    "name",
    [
        "berglog_sample_a.txt",
        "berglog_sample_setlog_a.txt",
        "loganalyse_440a_sample.txt",
        "loganalyse_sm_sample.txt",
        "nbr/nbr_sample_stage3.log",
    ],
)
def test_testdata_is_recognised(name: str) -> None:
    lines = list(read_log(TESTDATA / name))
    old = [ln for ln in lines if ln.format == "old"]
    assert old
    assert sum(bool(ln.event) for ln in old) / len(old) > 0.85


@pytest.mark.parametrize(
    "text",
    ["", "   ", "[LOGGER] connected to 192.0.2.1:2323", "Call: DK5EN-90", "--info", HOST],
)
def test_no_log_line(text: str) -> None:
    line = parse_line(text)
    assert (line.format, line.event, line.broken) == ("none", "", False)


def test_blank_fw_sub_version_is_left_out() -> None:
    line = parse_line("MH-LoRa: " + PACKET.replace("FW:35:t", "FW:00: "))
    assert (line.broken, line.values["fw"], "fwsub" in line.values) == (False, 0, False)


@pytest.mark.parametrize(
    "stamp",
    ["10:45:02 ", "17:17:36.949 ", "1797623985.926 ", "2026-09-24T00:00:09Z "],
)
def test_recorder_stamps(stamp: str) -> None:
    line = parse_line(stamp + "00:00:08 [MC-DBG] RX_DEDUP_NEW msg_id=0A0B0C0D")
    assert (line.event, line.prefix, line.node_time) == ("rx.dedup", stamp, "00:00:08")


def test_old_line_of_unknown_kind() -> None:
    for text in ("[INFO]...something new", "00:00:01 whatever this is", "x" * 9000 + "[GW]"):
        line = parse_line("00:00:01 " + text)
        assert (line.format, line.event) == ("old", "")


@pytest.mark.parametrize(
    "text",
    [
        "~1",
        "~1 38",
        "~1 3812.407 5121 I",
        "~1 3812.407 99999 I gw.rx",
        "~1 3812.407 5121 I gw.rx type",
        '~1 3812.407 5121 I sys.boot text="cut in the mid',
        '~1 3812.407 5121 I sys.boot text="ends in escape\\"',
        "00:00:08 [LOG] 064 ! xE9F11102 H02 S0 T0 M00 DK5EN-91>*!4800.00N HW:43 MOD:8/",
        "[NBR]|ME|238|DK5EN-91",
    ],
)
def test_cut_lines_are_broken_and_kept(text: str) -> None:
    line = parse_line(text)
    assert line.broken and line.raw == text


def test_unknown_version_event_and_name() -> None:
    line = parse_line("~2 whatever comes next")
    assert (line.format, line.version, line.broken, line.event) == ("new", 2, False, "")
    line = parse_line("~1 1.000 1 I new.thing colour=blue n=3")
    assert (line.event, line.values, line.broken) == (
        "new.thing",
        {"colour": "blue", "n": "3"},
        False,
    )


def test_mixed_file_gaps_wrap_reboot_and_clock(tmp_path: Path) -> None:
    def new(up: float, number: int, event: str = "gw.rx", **values: object) -> str:
        return HOST + format_line(event, values, up, number)

    path = tmp_path / "mixed.log.gz"
    rows = [
        "H02 S0 T0 M00 tail of a line the recording started in",
        "[MC-DBG] RX_DEDUP_NEW msg_id=0A0B0C0D",
        new(10.0, 65534),
        new(11.0, 65535, "sys.clock", time="2026-09-24T12:00:00"),
        new(12.0, 0),
        new(13.0, 5),
        new(2.0, 0, "sys.boot"),
        new(3.0, 1),
    ]
    with gzip.open(path, "wt", encoding="utf-8") as fh:
        fh.write("\n".join(rows) + "\n")
    got = list(read_log(path))
    assert [ln.format for ln in got] == ["none", "old", "new", "new", "new", "new", "new", "new"]
    assert [ln.gap for ln in got] == [0, 0, 0, 0, 0, 4, 0, 0]
    assert [ln.reboot for ln in got] == [False] * 6 + [True, False]
    assert got[2].wall is None
    assert got[4].wall.isoformat() == "2026-09-24T12:00:01"
    assert got[6].wall is None


HOSTILE = [
    "x" * 100_000,
    " " * 100_000 + "x",
    "[" * 100_000,
    "[LOG] " + "1 " * 50_000,
    "00:00:01 [LOG] 064 ! xE9F11102 H02 S0 T0 M00 " + " HW:1 RSSI:1" * 8000,
    "[MC-DBG] RX_SILENCE t=1 " + "mode= drv= " * 9000,
    "~1 1.000 1 I sys.boot " + "a=1 " * 25_000,
    '~1 1.000 1 I sys.boot text="' + "\\" * 100_001,
    "~1 1.000 1 I sys.boot " + "a" * 100_000,
    "~" + "1" * 100_000,
    "~1 1.000 1 I rx.done rssi=" + "9" * 100_000,
    "[NBR]|" + "|" * 100_000,
    "2026-09-24 00:00:00." + "1" * 100_000,
]


def test_hostile_input_returns_quickly_and_never_raises() -> None:
    near = [p.pattern.split("{")[0] + " a;" * 2500 for p in load_patterns() if p.regex]
    started = time.perf_counter()
    for text in HOSTILE:
        parse_line(text)
    assert time.perf_counter() - started < 2.0
    started = time.perf_counter()
    for text in near:
        parse_line(text)
    assert time.perf_counter() - started < 10.0
    for junk in ("\x00\udcff\ufffd", "~1 \x00", b"\xff\xfe", None, 5):
        parse_line(junk)


def test_convert_and_stats(tmp_path: Path, capsys: pytest.CaptureFixture[str]) -> None:
    old, new = tmp_path / "old.log", tmp_path / "new.log"
    rows = [
        "2026-09-24 23:59:58.000  CLIENT SETUP",
        "2026-09-24 23:59:59.000  23:59:59 [MC-DBG] RX_DEDUP_NEW msg_id=0A0B0C0D",
        "2026-09-25 00:00:01.000  00:00:01 [LOG] " + PACKET + TAIL,
        "2026-09-25 00:00:02.000  Call: DK5EN-90",
        "2026-09-25 01:30:00.000  01:30:00 [GW];keep;tx;ok;1;ms;19719060",
        "[INFO]...unknown \udcff byte",
    ]
    old.write_bytes(("\n".join(rows) + "\n").encode("utf-8", "surrogateescape"))
    assert main(["convert", str(old), str(new)]) == 0
    before = [ln for ln in read_log(old) if ln.event]
    after = [ln for ln in read_log(new) if ln.event and ln.event != "sys.clock"]
    # the millis stamps are the uptime now and are not written a second time
    assert " ms=" not in new.read_text(errors="replace")
    values = [
        {**ln.values, "ms": round(ln.uptime * 1000)} if "ms" in was.values else ln.values
        for ln, was in zip(after, before, strict=True)
    ]
    assert [(ln.event, v, ln.prefix) for ln, v in zip(after, values, strict=True)] == [
        (ln.event, ln.values, ln.prefix) for ln in before
    ]
    out = list(read_log(new))
    assert not any(ln.gap or ln.broken for ln in out)
    clocks = [ln.values["time"] for ln in out if ln.event == "sys.clock"]
    # the second one: at the first millis stamp the uptime jumps from the estimate to it
    assert clocks == ["2026-09-24T23:59:59", "2026-09-25T00:00:01", "2026-09-25T01:30:00"]
    assert out[-2].wall.isoformat() == "2026-09-25T01:30:00"
    assert new.read_bytes().splitlines()[-1] == old.read_bytes().splitlines()[-1]
    assert "Call: DK5EN-90" in new.read_text(encoding="utf-8", errors="replace")
    assert main(["stats", str(old)]) == 0
    assert "[INFO]...unknown" in capsys.readouterr().out
    assert main(["stats", str(tmp_path / "absent")]) == 1
    assert convert(new, tmp_path / "again.log") == len(out)
    with pytest.raises(ValueError):
        convert(old, old)


# ---------------------------------------------------------------- the vocabulary

#: identifiers of the wire format and the radio state machine, kept in upper case
UPPER_VALUES = {
    "IDLE",
    "RX_LISTEN",
    "RX_PROCESS",
    "TX_PREPARE",
    "TX_ACTIVE",
    "TX_DONE",
    "BEAT",
    "CONF",
    "OTHER",
    "GATE",
}


def test_fixed_values_are_short_words() -> None:
    bad = [
        (pat.event, name, value)
        for pat in load_patterns()
        for name, value in pat.fixed.items()
        if name == "text"
        or len(value) > 14
        or not (value in UPPER_VALUES or re.fullmatch(r"[a-z0-9_]+", value))
    ]
    assert not bad


def test_one_type_per_name_and_text_last() -> None:
    types: dict[str, set[str]] = {}
    for event in EVENTS.values():
        for name, kind in event.values.items():
            assert kind in AWKWARD, (event.name, name, kind)
            types.setdefault(name, set()).add(kind)
        assert [n for n, k in event.values.items() if k == "text"] in ([], ["text"]), event.name
        assert "text" not in list(event.values)[:-1], event.name
    assert not {name: kinds for name, kinds in types.items() if len(kinds) > 1}


#: placeholder type -> (printed in the old line, value read from it)
SAMPLES = {
    "int": ("7", "7"),
    "num": ("-1.5", "-1.5"),
    "hex": ("0A", "0A"),
    "byte": ("3A", ":"),
    "x2": ("2E", "46"),
    "dump": ("0A 0B", "0A0B"),
    "slug": ("SX1262 V3", "sx1262_v3"),
    "cdate": ("Sep  6 2026", "2026-09-06"),
    "char": ("x", "x"),
    None: ("q7q", "q7q"),
}
_HOLE = re.compile(r"\{\{|\}\}|\{(\*|[a-z_0-9]+)(?::([a-z0-9]+))?\}")


def _sample(pat: OldPattern) -> tuple[str, dict[str, str]]:
    """An old line that fits the pattern, and the values it holds."""
    values = dict(pat.fixed)

    def fill(m: re.Match[str]) -> str:
        if m[1] is None:
            return m[0][0]
        printed, value = SAMPLES[m[2]]
        if m[1] == "*":
            return printed
        values[m[1]] = value
        return printed

    return _HOLE.sub(fill, pat.pattern), values


def test_every_pattern_reads_its_own_line() -> None:
    wrong = []
    seen: set[str] = set()
    for pat in load_patterns():
        # two places of the firmware printed the same line: the first row reads it, a later
        # one only says how its event is written as that line
        if pat.regex is None or pat.pattern in seen:
            continue
        seen.add(pat.pattern)
        text, raw = _sample(pat)
        spec = EVENTS[pat.event].values
        want = {name: convert_value(spec.get(name, "int"), value) for name, value in raw.items()}
        line = parse_line("00:00:01 " + text)
        if (line.event, line.values, line.broken) != (pat.event, want, False):
            wrong.append((pat.event, pat.pattern, line.event, line.values))
    assert not wrong, f"{len(wrong)} rows: {wrong[:8]}"


@pytest.mark.parametrize(
    ("label", "event", "via"),
    [
        ("[LOG] ", "rx.pkt", "log"),
        ("MH-LoRa: ", "rx.pkt", "mh"),
        ("RX-LoRa: ", "rx.pkt", "rf"),
        ("RX-LoRa2 ", "rx.pkt", "rf2"),
        ("RX-UDP ", "rx.pkt", "udp"),
        ("TX-LoRa: ", "tx.pkt", "rf"),
        ("TX-Lora: ", "tx.pkt", "rf"),
        ("TX-UDP ", "tx.pkt", "udp"),
        ("[MESHu]...TX-UDP ", "tx.pkt", "udp"),
        ("NEW-TXT: ", "tx.pkt", "new_txt"),
        ("NEW-POS: ", "tx.pkt", "new_pos"),
        ("NEW-HEY: ", "tx.pkt", "new_hey"),
        ("NEW-PING: ", "tx.pkt", "new_ping"),
        ("NEW-ACK: ", "tx.pkt", "new_ack"),
        ("KISS-POS: ", "tx.pkt", "kiss_pos"),
    ],
)
def test_packet_label_tells_heard_from_sent(label: str, event: str, via: str) -> None:
    line = parse_line(label + PACKET)
    assert (line.event, line.values["via"], line.broken) == (event, via, False)
    assert set(line.values) <= set(EVENTS[event].values)


@pytest.mark.parametrize("kind", sorted(NBR_FIELDS))
def test_every_nbr_kind_uses_listed_names(kind: str) -> None:
    names = NBR_FIELDS[kind][0].split()
    line = parse_line("[NBR]|" + "|".join([kind] + ["1"] * len(names)))
    assert (line.event, line.broken) == ("nbr.rec", False)
    assert list(line.values) == ["kind", *names]
    assert set(line.values) <= set(EVENTS["nbr.rec"].values)


def test_ack_to_phone_reads_id_and_status() -> None:
    # printed as type, four id bytes, status, last byte: the type is not the id
    line = parse_line("ACK to Phone  41 1AE1E1AE 01 00")
    assert (line.event, line.values) == (
        "msg.ack",
        {"by": "phone", "msg": "1AE1E1AE", "status": "01"},
    )


@pytest.mark.parametrize(
    "text",
    [
        "[MCP] key:s3cr3 command: A1 on",
        "[WIFI]...ST no ssid<home> pwd<s3cr3> not connected",
    ],
)
def test_no_secret_in_the_values(text: str) -> None:
    line = parse_line(text)
    assert line.event and "s3cr3" not in str(line.values)
