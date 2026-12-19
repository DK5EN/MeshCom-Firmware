"""tools/bench/mc5_format.py on canned logs and pages: long text, gap, queue order, cap, type 24, destinations."""

from __future__ import annotations

import sys
from pathlib import Path

import pytest

TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS / "bench"))
sys.path.insert(0, str(TOOLS))

import mc5_format as F  # noqa: E402
from lora_corpus import mc5_frame  # noqa: E402

SND, RCV = "DK5EN-1", "DK5EN-14"
FIRST = (5 << 12) | 997  # counters 997, 998, 999 and then 0


def page(parts: list[tuple[int, str]]) -> list[F.Msg]:
    return F.parse_page(F.canned_page([(i, SND, "9999", t) for i, t in parts]))


def parts_of(text: str, n: int, first: int = FIRST) -> list[tuple[int, str]]:
    return [(i, t) for i, _, _, t in F.cut_parts(text, n, first)]


def test_good_text_is_put_together_byte_for_byte() -> None:
    text = F.make_text("t", 330)
    assert F.eval_long(page(parts_of(text, 3)), SND, text, FIRST, 3)["verdict"] == "PASS"


def test_counters_wrap_after_999() -> None:
    text = F.make_text("t", 330)
    got = parts_of(text, 4, FIRST)
    got[3] = (got[3][0] - 1000, got[3][1])  # 997, 998, 999, 0
    assert F.ctr(got[3][0]) == 0
    assert F.eval_long(page(got), SND, text, FIRST, 4)["verdict"] == "PASS"


def test_missing_part_is_counted_not_failed() -> None:
    text = F.make_text("t", 330)
    got = parts_of(text, 3)
    r = F.eval_long(page(got[:1] + got[2:]), SND, text, FIRST, 3)
    assert (r["verdict"], r["missing"], r["got"]) == ("PARTIAL", 1, 2)
    assert F.eval_long([], SND, text, FIRST, 3)["missing"] == 3


def test_wrong_order_is_a_fail() -> None:
    text = F.make_text("t", 330)
    got = parts_of(text, 3)
    got[0], got[1] = (
        (got[0][0], got[1][1]),
        (got[1][0], got[0][1]),
    )  # counters in order, part numbers swapped
    r = F.eval_long(page(got), SND, text, FIRST, 3)
    assert r["verdict"] == "FAIL" and "order" in str(r["why"])


def test_wrong_byte_is_a_fail() -> None:
    text = F.make_text("t", 330)
    got = parts_of(text, 3)
    got[1] = (got[1][0], got[1][1].replace("e", "f", 1))
    r = F.eval_long(page(got), SND, text, FIRST, 3)
    assert r["verdict"] == "FAIL" and "bytes" in str(r["why"])


def test_a_trimmed_tail_space_is_a_fail() -> None:
    text = "x" * 50 + " " + "y" * 50 + " " + "z" * 50
    got = [(FIRST, "(1/2) " + "x" * 50 + " "), (FIRST + 1, "(2/2) " + "y" * 50 + " " + "z" * 50)]
    assert F.eval_long(page(got), SND, text, FIRST, 2)["verdict"] == "PASS"
    got[0] = (FIRST, got[0][1].rstrip())  # the join adds nothing: a lost space is a lost byte
    assert F.eval_long(page(got), SND, text, FIRST, 2)["verdict"] == "FAIL"


def test_emcom_marker_on_every_part() -> None:
    text = F.make_text("t", 330, "[EMCOM] ")
    got = parts_of(text, 3)
    assert F.eval_long(page(got), SND, text, FIRST, 3)["verdict"] == "PASS"
    got[2] = (got[2][0], got[2][1].removeprefix("[EMCOM] "))
    assert F.eval_long(page(got), SND, text, FIRST, 3)["verdict"] == "FAIL"


def rx_line(i: int, src: str, text: str, path: str = "", dup: str = "n") -> str:
    p = f"{src},{path}" if path else src
    return f"[LOG] 059 : x{i:08X} H04 S0 T0 M00 {p}>9999:{text} HW:46 RSSI:-60 SNR:6 DUP:{dup} OWN:- t=1"


def test_capture_view_keeps_text_and_first_sight_only() -> None:
    lines = [
        (1.0, rx_line(0x10A, SND, "(1/2) abc ")),
        (2.0, rx_line(0x10A, SND, "(1/2) abc ", "DK5EN-90", "d")),
    ]
    m = F.parse_capture(lines)
    assert [(x.id, x.src, x.to, x.text) for x in m] == [(0x10A, SND, "9999", "(1/2) abc ")]


def test_lt_line_and_capture_judgement(tmp_path: Path) -> None:
    text = F.make_text("t", 190)
    got = F.cut_parts(text, 2, 0x5000 | 20)
    logs = {
        SND: [(10.0, f"[LT];tx;first;{0x5000 | 20};parts;2")],
        RCV: [(11.0 + k, rx_line(i, SND, t)) for k, (i, _, _, t) in enumerate(got)],
    }
    ev = {
        "idx": 0,
        "block": "long",
        "kind": "long",
        "case": "c",
        "sender": SND,
        "text": text,
        "listen": {RCV: 5},
        "t0": 9.0,
        "t1": 30.0,
    }
    rows = F.analyse_event(tmp_path, ev, logs)
    assert [(r["to"], r["mode"], r["verdict"]) for r in rows] == [(RCV, "L5 capture", "PASS")]
    logs[SND] = []
    assert F.analyse_event(tmp_path, ev, logs)[0]["verdict"] == "FAIL"


def tx(i: int, t: float, text: str) -> tuple[float, str]:
    return (t, f"21:20 TX-LoRa  059 : x{i:08X} H04 S0 T0 M00 {SND}>9999:{text} HW:43")


def sends(order: list[str]) -> list[dict[str, object]]:
    return [
        {"kind": k, "text": f"{k}{n}", "t0": 100.0 + n * 0.3, "t1": 100.3 + n * 0.3}
        for n, k in enumerate(order)
    ]


QUEUE = ["o"] * 6 + ["u", "e"]


def test_emcom_order_right() -> None:
    s = sends(QUEUE)
    air = ["o0", "u6", "e7", "o1", "o2", "o3", "o4", "o5"]  # o0 already left, the rest waited
    lines = [tx(i + 1, 101.0 + i * 5, t) for i, t in enumerate(air)]
    r = F.eval_order(F.parse_tx(lines), s)
    assert (r["verdict"], r["waiting"], r["sequence"]) == ("PASS", 5, "o u e o o o o o")


def test_emcom_order_wrong() -> None:
    s = sends(QUEUE)
    air = ["o0", "o1", "u6", "e7", "o2", "o3", "o4", "o5"]  # o1 was still waiting and went first
    r = F.eval_order(F.parse_tx([tx(i + 1, 101.0 + i * 5, t) for i, t in enumerate(air)]), s)
    assert r["verdict"] == "FAIL" and "waiting" in str(r["why"])
    r = F.eval_order(
        F.parse_tx(
            [
                tx(i + 1, 101.0 + i * 5, t)
                for i, t in enumerate(["o0", "e7", "u6", "o1", "o2", "o3", "o4", "o5"])
            ]
        ),
        s,
    )
    assert r["verdict"] == "FAIL"


def test_emcom_order_inconclusive_when_nothing_waited() -> None:
    s = sends(QUEUE)
    air = ["o0", "o1", "o2", "o3", "o4", "o5", "u6", "e7"]
    lines = [
        tx(i + 1, 90.0 + i, t) for i, t in enumerate(air)
    ]  # all out before the urgent text was queued
    assert F.eval_order(F.parse_tx(lines), s)["verdict"] == "INCONCLUSIVE"


def cap_sends() -> list[dict[str, object]]:
    return [
        {"kind": "e", "text": f"[EMCOM] c{n}", "t0": 50.0 + n, "t1": 50.5 + n} for n in range(6)
    ]


def test_cap_line_at_the_sixth_and_sixth_still_sent() -> None:
    s = cap_sends()
    lines = [(55.2, f"[EMC];cap;{SND}")]
    air = F.parse_tx([tx(i, 60.0 + i, f"[EMCOM] c{i}") for i in range(6)])
    assert F.eval_cap(lines, SND, s, air)["verdict"] == "PASS"
    assert F.eval_cap([(53.2, f"[EMC];cap;{SND}")], SND, s, air)["verdict"] == "FAIL"  # at the 4th
    assert F.eval_cap([], SND, s, air)["verdict"] == "FAIL"
    assert F.eval_cap(lines, SND, s, air[:5])["verdict"] == "FAIL"  # 6th not sent


def test_gap_texts_arrive_unchanged() -> None:
    texts = ["(1/3) aaa ", "short", "(3/3) ccc"]
    ids = [0x2000 + 40, 0x2000 + 41, 0x2000 + 42]
    air = F.parse_tx([tx(i, 1.0 + k, t) for k, (i, t) in enumerate(zip(ids, texts))])
    view = [F.Msg(i, SND, "9999", t) for i, t in zip(ids, texts)]
    r = F.eval_gap(view, SND, texts, air)
    assert (r["verdict"], r["counters_fit"]) == ("PASS", True)
    view[0] = view[0]._replace(text="(1/3) aaa")
    assert F.eval_gap(view, SND, texts, air)["verdict"] == "FAIL"
    assert F.eval_gap(view[1:], SND, texts, air)["verdict"] == "PARTIAL"


def rm_frame(reply: int, ctr: int) -> str:
    f = {
        "type": 24, "call": "DK5EN", "ssid": 1 if not reply else 14, "id": 7, "server": 0, "track": 0, "mesh": 1,
        "offline": 0, "targeted": 0, "hop": 4, "prio": 0, "relays": [], "to": "call:DK5EN:14" if not reply else "call:DK5EN:1",
        "reply": reply, "ctr": ctr, "cmd": 2, "res": 0, "kind": 0, "tag": bytes(range(1, 9)), "text": b"ok v=1" if reply else b"",
    }  # fmt: skip
    return mc5_frame.encode(f).hex()


def rm_logs(
    cmd_air: bool, reply_air: bool, n: int = 1_800_000_000
) -> dict[str, list[tuple[float, str]]]:
    rx = "[MC5];rx;id;00000007;len;30;rssi;-50;snr;5;hex;"
    return {
        SND: [(12.0, rx + rm_frame(1, n))] if reply_air else [],
        RCV: ([(11.0, rx + rm_frame(0, n)), (11.1, "[RM];ok;ctr;1")] if cmd_air else []),
    }


EV = {"sender": SND, "target": RCV, "ctr": 1_800_000_000, "t0": 10.0, "t1": 20.0}


def test_type_24_on_air_and_reply_recognised() -> None:
    r = F.eval_rm(rm_logs(True, True), EV)
    assert (r["verdict"], r["cmd_type24"], r["reply_type24"]) == ("PASS", True, True)
    assert r["target"] == ["ok:ctr"]
    assert F.eval_rm(rm_logs(True, False), EV)["why"] == "no reply at the sender"
    assert F.eval_rm(rm_logs(False, False), EV)["why"] == "no type 24 command on air"
    assert F.eval_rm(rm_logs(True, True, n=5), EV)["verdict"] == "FAIL"  # another counter


def test_rm_output_has_no_tag(tmp_path: Path) -> None:
    ev = {"idx": 0, "block": "rm", "kind": "rm", "case": "c", "cmd": "status", **EV}
    out = str(F.analyse_event(tmp_path, ev, rm_logs(True, True)))
    assert "tag" not in out.replace("target", "")


def test_position_further_values_per_sender() -> None:
    more = f"[MC5];rx;more;{SND};1=125;7=3300;9=215"
    logs = {RCV: [(5.0, more)], "DK5EN-92": [(5.1, more)], SND: []}
    r = F.eval_pos(logs, SND, 1.0, 9.0, page_text="wind 12.5 km/h NTC 21.5")
    assert (r["verdict"], r["numbers"], r["rx"]) == ("PASS", [1, 7, 9], ["DK5EN-14", "DK5EN-92"])
    assert r["on_own_page"] == {1: True, 7: False, 9: True}
    logs["DK5EN-92"] = [(5.1, more.replace("7=3300", "7=3301"))]
    assert F.eval_pos(logs, SND, 1.0, 9.0)["verdict"] == "FAIL"
    assert F.eval_pos({RCV: []}, SND, 1.0, 9.0)["verdict"] == "NODATA"


def test_dm_acks_per_part() -> None:
    ack = lambda i: (5.0, f"[RETX] DM-ACK for retid:3 stop retransmit msg-id:{i:08X}")  # noqa: E731
    lines = [ack(FIRST), ack(FIRST + 1), ack(FIRST + 2)]
    assert F.eval_dm_acks(lines, 1.0, 9.0, FIRST, 3)["verdict"] == "PASS"
    r = F.eval_dm_acks(lines[:2], 1.0, 9.0, FIRST, 3)
    assert (r["verdict"], r["acks"]) == ("PARTIAL", 2)


@pytest.mark.parametrize(
    "dest", ["*", "", "TEST", "9", "DK5EN-98", "OE1XAR-1", "XX0XXX-1", "9999 "]
)
def test_forbidden_destination_refused(dest: str) -> None:
    with pytest.raises(ValueError):
        F.check_dest(dest)
    with pytest.raises(ValueError):
        F.send_text("127.0.0.1:1", dest, "x")  # refused before any connection


@pytest.mark.parametrize("dest", ["9999", "DK5EN-1", "DK5EN-14", "DK5EN-90", "DK5EN-92"])
def test_allowed_destinations(dest: str) -> None:
    assert F.check_dest(dest) == dest


def test_long_text_goes_as_post(monkeypatch: pytest.MonkeyPatch) -> None:
    seen = []

    class R:
        def __enter__(self) -> R:
            return self

        def __exit__(self, *a: object) -> None:
            return None

        def read(self, _n: int) -> bytes:
            return b"sendmessage ok"

    def fake(req: object, timeout: float = 0) -> R:
        seen.append((req.get_method(), req.full_url, req.data))  # type: ignore[attr-defined]
        return R()

    monkeypatch.setattr(F.urllib.request, "urlopen", fake)
    assert F.send_text("h", "9999", "short") == "ok"
    assert F.send_text("h", "9999", F.make_text("t", 560)) == "ok"
    assert seen[0][0] == "GET" and seen[0][2] is None
    assert seen[1][0] == "POST" and seen[1][1] == "http://h/sendmessage"
    assert seen[1][2].startswith(b"&tocall=9999&message=")


def test_self_test() -> None:
    assert F.self_test() == 0


def test_node_groups_reads_the_info_line() -> None:
    assert F.node_groups(" ...GC-1:9 GC-2:20 GC-3:232 GC-4:262 \n") == ["9", "20", "232", "262"]
    assert F.node_groups("no groups here") == []
