"""LOG-FORMAT-01 wave 3 step 1: how the lines of the converted firmware come back for the tools."""

from __future__ import annotations

import re
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / "tools" / "bench"))

import own_echo_bench  # noqa: E402
from tools.meshlog import ClassicTranslator, classic_lines, parse_line  # noqa: E402
from tools.meshlog.reader import EVENTS  # noqa: E402
from tools.meshlog.writer import convert_lines  # noqa: E402


def new(body: str, up: float = 100.0, number: int = 1, level: str = "D") -> str:
    return f"~1 {up:.3f} {number} {level} {body}\n"


def back(*bodies: str) -> list[str]:
    """The old lines for these new lines, without the node time."""
    lines = [new(b, 100.0 + i, i) for i, b in enumerate(bodies)]
    return [re.sub(r"^\d\d:\d\d:\d\d ", "", x.rstrip("\n")) for x in classic_lines(lines)]


def read_old(text: str):
    (line,) = [p for p in map(parse_line, convert_lines([text + "\n"])) if p.event != "sys.clock"]
    return line


# -- own echo (the released slot and the skip)


def test_a_released_slot_keeps_its_wording_and_carries_the_id() -> None:
    assert back("ring.stop why=echo slot=3 msg=1AE1E14E") == [
        "[RETX] echo on READY slot, released retid:3 msg-id:1AE1E14E"
    ]
    assert back("ring.stop why=echo slot=3") == ["[RETX] echo on READY slot, released retid:3"]
    assert back("ring.stop why=echo what=skip slot=3 msg=1AE1E14E") == [
        "[MC-DBG] ACK_SKIP_READY slot=3 msg_id=1AE1E14E"
    ]
    old = read_old("[MC-DBG] ACK_SKIP_READY slot=3 msg_id=1AE1E14E")
    assert old.values["what"] == "skip"
    assert "nothing was stopped" in EVENTS["ring.stop"].meaning


def test_own_echo_bench_finds_the_released_id_in_the_translated_line() -> None:
    lines = [
        "2026-10-25 08:03:41.000  [MC-DBG] RING_WRITE slot=0 type=3A status=00 len=39 msg_id=1AE1E14E queued=0/20 src=user_msg",
        "2026-10-25 08:03:44.000  [RETX] echo on READY slot, released retid:0 msg-id:1AE1E14E",
    ]
    assert own_echo_bench.NodeEvents(lines).released.keys() == {"1AE1E14E"}


# -- send queue


def test_ring_add_comes_back_as_write_prio_and_rank() -> None:
    add = "ring.add slot=2 type=: status=00 len=39 msg=1AE1E14E queued=3 size=20 prio=4 rank={} timing_prio=2 src=relay"
    write = (
        "[MC-DBG] RING_WRITE slot=2 type=3A status=00 len=39 msg_id=1AE1E14E queued=3/20 src=relay"
    )
    prio = "[MC-DBG] RING_PRIO slot=2 prio=4"
    assert back(add.format(1)) == [write, prio, "[MC-DBG] RING_RANK slot=2 rank=1 timing_prio=2"]
    assert back(add.format(0)) == [write, prio]
    assert back(
        "ring.add slot=2 type=: status=00 len=39 msg=1AE1E14E queued=3 size=20 src=relay"
    ) == [write]
    assert back("ring.add slot=2 prio=4") == [prio]
    old = read_old(write)
    assert old.values["size"] == 20 and "prio" not in old.values


def test_the_line_tools_find_their_queue_decisions_again() -> None:
    sys.path.insert(0, str(ROOT / "tools"))
    import traceharvest

    got = back(
        "ring.add slot=2 type=: status=00 len=39 msg=1AE1E14E queued=3 size=20 prio=4 src=relay"
    )
    assert traceharvest._RING_WRITE.search(got[0]) and traceharvest._RING_PRIO.search(got[1])


def test_feed_gives_every_line_the_stamp_and_the_line_end() -> None:
    stamp = "2026-12-23 12:00:00.000  "
    out = ClassicTranslator().feed(
        stamp
        + "~1 1.000 1 D ring.add slot=2 type=: status=00 len=39 msg=1AE1E14E queued=3 size=20 prio=4 src=relay\r\n"
    )
    assert out is not None and out.count("\r\n") == 2 and out.count(stamp) == 2
    assert len(list(classic_lines([out.split("\r\n")[0]]))) == 1


# -- gateway server


def test_gw_server_comes_back_as_the_server_line_of_the_net_matrix() -> None:
    import gw_net_matrix

    got = back("gw.server server=OE host=44.143.8.143 net=hamnet ntp=ntp.hc.r1.ampr.org")
    assert len(got) == 1 and gw_net_matrix.RE_SRV.search(got[0]), got
    old = read_old("[WIFI]...GW OE hamnet UDP-DEST 44.143.8.143 NTP-DEST ntp.example")
    assert old.event == "gw.server" and old.values["ntp"] == "ntp.example"
    assert back(
        f"gw.server what={old.values['what']} server=OE net=hamnet host=44.143.8.143 ntp=ntp.example"
    ) == ["[WIFI]...GW OE hamnet UDP-DEST 44.143.8.143 NTP-DEST ntp.example"]


# -- relay decisions


@pytest.mark.parametrize(
    ("res", "marker"),
    [
        ("loop", "RELAY_LOOP_BLOCKED own_call_in_path"),
        ("pathfull", "RELAY_PATH_FULL"),
        ("toolong", "RELAY_TOO_LONG"),
    ],
)
def test_a_refused_relay_keeps_its_marker(res: str, marker: str) -> None:
    got = back(f"relay.queue msg=1AE1E14E type=: hop=02 res={res} prio=0 slot=-1")
    assert got[0] == f"[MC-DBG] {marker}" and got[1].startswith(
        "[LOG] RLY x1AE1E14E : H02 q=" + res
    ), got
    assert len(got) == 2
    # a converted old recording has both lines already: no second marker
    old = [f"[MC-DBG] {marker}", f"[LOG] RLY x1AE1E14E : H02 q={res} prio=0 slot=-1"]
    again = [x.rstrip("\n") for x in classic_lines(convert_lines([t + "\n" for t in old]))]
    assert len(again) == 2 and again[0] == old[0] and old[1] in again[1], again
    # and one recorded without --loradebug does not gain one
    again = [x.rstrip("\n") for x in classic_lines(convert_lines([old[1] + "\n"]))]
    assert len(again) == 1 and old[1] in again[0], again


def test_relay_results_are_spelled_as_the_firmware_sends_them() -> None:
    sent = set(
        re.findall(
            r'rly_reason = "([a-z]+)"',
            (ROOT / "src" / "lora_functions.cpp").read_text(encoding="utf-8"),
        )
    )
    table = (ROOT / "tools" / "meshlog" / "old_lines.tsv").read_text(encoding="utf-8")
    listed = set(re.findall(r"^relay\.queue\tres=(\S+)\t", table, re.M)) - {"queued"}
    assert listed <= sent, listed - sent


# -- values that must not get lost


def test_clock_request_keeps_the_time() -> None:
    assert back("clock.ntp res=ok utc=12:13:14") == ["TimeClient now (UTC): 12:13:14"]
    assert back("clock.ntp res=ok") == ["TimeClient now (UTC):"]


def test_gateway_hold_lines_keep_their_values() -> None:
    for old in (
        "[GW];hold;drop;age;total;3",
        "[GW];hold;outage;end;dur_s;61;held;2;drop_full;0;drop_age;1",
        "[GW];hold;replay;done;replayed;4;held;0;drop_full;0;drop_age;1",
    ):
        new = read_old(old)
        assert new.event == "gw.hold" and "text" not in new.values, old
        again = [
            re.sub(r"^\d\d:\d\d:\d\d ", "", x.rstrip("\n"))
            for x in classic_lines(convert_lines([old + "\n"]))
        ]
        assert old in again


# -- one occurrence, one core event


DETAIL = {
    'tx.debug what=aprs_text text="4800.00N/01100.00E-Test"': "TX-APRS:4800.00N/01100.00E-Test",
    "tx.debug what=radio_tx len=40 kind=aprs": "[MC-DBG] RADIO_TX len=40 kind=aprs",
    "tx.debug what=ring_read slot=1 prio=3 type=: status=FF len=39 msg=1AE1E14E retry=0 queued=1 size=20 lat_ms=12": "[MC-DBG] RING_TX_READ slot=1 prio=3 type=3A status=FF len=39 msg_id=1AE1E14E retry=0 queued=1/20 lat=12ms",
    "rx.debug what=rx_error": "OnRxError",
    "rx.debug what=crc rssi=-118 snr=-9": "[MC-DBG] RX_ERROR rssi=-118 snr=-9 ts=100000",
    "rx.debug what=ack_hash hash=00ABCD len=11": "[MC-DBG] ACK_APPENDIX hash=00ABCD len=11",
    "radio.state from=TX_ACTIVE to=TX_DONE rc=0": "[MC-SM] TX_ACTIVE -> TX_DONE rc=0",
    "radio.state from=TX_ACTIVE to=TX_DONE rc=-1 why=timeout": "[MC-SM] TX_ACTIVE -> TX_DONE rc=-1",
}


@pytest.mark.parametrize("body", DETAIL, ids=lambda b: b[:30])
def test_a_detail_line_keeps_the_wording_and_is_no_core_event(body: str) -> None:
    got = back(body)
    assert len(got) == 1 and got[0].endswith(DETAIL[body]), got
    event = body.split(" ")[0]
    assert event in EVENTS and not EVENTS[event].core, event
    # and the old line reads as the same event
    old = read_old("12:00:00 " + DETAIL[body] if DETAIL[body].startswith("TX-") else DETAIL[body])
    assert old.event == event, (old.event, event)


def test_the_firmware_prints_one_core_line_per_occurrence() -> None:
    src = (ROOT / "src" / "lora_functions.cpp").read_text(encoding="utf-8")
    calls = re.findall(r"""mlog\('.', "((?:rx|tx)\.(?:drop|start|done|fail|pkt)\b[^"]*)""", src)
    assert [c for c in calls if c.startswith("rx.pkt")] == []  # the packet writer prints these
    assert sorted(c for c in calls if c.startswith("tx.done")) == ["tx.done"]
    assert [c for c in calls if c.startswith("tx.start")] == [
        c for c in calls if c.startswith("tx.start msg=")
    ]
    assert len([c for c in calls if c.startswith("tx.start")]) == 1
    assert [c for c in calls if c.startswith("tx.fail why=done")] == []
    assert len([c for c in calls if c.startswith(("rx.drop why=crc", "rx.drop why=rx_error"))]) == 1


# -- one new line that stands for several old ones


@pytest.mark.parametrize(
    ("body", "old"),
    [
        (
            "gps.fix fix=yes sats=7 hdop=1.2 utc=09:00:00 date=2026.12.23 lat=48.1 lon=11.2 alt=400.0",
            [
                "[GPS ]...fix:yes sat:7 hdop:1.2",
                "[GPS ]...Time <UTC>: 09:00:00 / Date: 2026.12.23",
                "[GPS ]...position  : lat:48.1 lon:11.2 alt:400.0",
            ],
        ),
        (
            "gps.fix fix=no sats=3 hdop=9.9 utc=09:00:03 date=2026.12.23",
            [
                "[GPS ]...fix:no sat:3 hdop:9.9",
                "[GPS ]...Time <UTC>: 09:00:03 / Date: 2026.12.23",
            ],
        ),
        (
            "tx.gate from=IDLE to=TX_PREPARE rc=0 qlen=3 cad_attempt=2",
            [
                "[MC-SM] IDLE -> TX_PREPARE rc=0",
                "[MC-DBG] TX_GATE_ENTER qlen=3 cad_attempt=2",
            ],
        ),
        (
            "radio.util rx_ms=100 tx_ms=50 util=3 onrx_max_ms=20 warn=1 limit_ms=50",
            [
                "[MC-DBG] CHANNEL_UTIL rx=100ms tx=50ms util=3%",
                "[MC-DBG] ONRXDONE_STATS max=20ms warn=1 (>50ms)",
            ],
        ),
        (
            "eth.state ip=1.2.3.4 gw=1.2.3.1 dns=1.1.1.1 mask=255.255.255.0",
            [
                "Ethernet.localIP(): 1.2.3.4",
                "My IP address: 1.2.3.4",
                "Default GW address: 1.2.3.1",
                "DNS address: 1.1.1.1",
            ],
        ),
    ],
)
def test_a_joined_line_comes_back_as_all_its_old_lines(body: str, old: list[str]) -> None:
    assert back(body) == old
