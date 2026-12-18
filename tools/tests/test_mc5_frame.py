"""Tests for the MC5 reference codec (tools/lora_corpus/mc5_frame.py) and its vector exporter.

Golden files: test/golden/mc5/{hand,reject,vectors}.txt. Every callsign here is invented.
"""

from __future__ import annotations

import random
import sys
from pathlib import Path

import pytest

TOOLS = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(TOOLS))

from lora_corpus import mc5_frame as M  # noqa: E402
from lora_corpus import mc5_vectors as V  # noqa: E402
from lora_corpus.parse import (
    KIND_ACK,
    KIND_AT_OTHER,
    KIND_HEY,
    KIND_POS,
    KIND_TXT,
    KIND_TXT_ACK,
    Frame,
)  # noqa: E402

GOLDEN = TOOLS.parent / "test" / "golden" / "mc5"


def _lines(name: str) -> list[str]:
    text = (GOLDEN / name).read_text()
    return [ln for ln in text.splitlines() if ln and not ln.startswith("#")]


HAND = _lines("hand.txt")
REJECT = _lines("reject.txt")
VECTORS = _lines("vectors.txt")


def test_golden_files_are_not_empty() -> None:
    assert len(HAND) >= 15
    assert len(REJECT) >= 40
    assert len(VECTORS) >= 250


@pytest.mark.parametrize("line", HAND + VECTORS)
def test_line_round_trip_both_directions(line: str) -> None:
    data, frame = M.parse_line(line)
    assert M.decode(data) == frame
    assert M.encode(frame) == data
    assert M.vector_line(frame) == line
    assert M.text_line(frame) == line.partition("|")[2]


@pytest.mark.parametrize("line", REJECT)
def test_reject_vectors_are_rejected(line: str) -> None:
    hexpart = line.partition("|")[0]
    with pytest.raises(M.FrameError):
        M.decode(bytes.fromhex(hexpart))


def test_vectors_file_is_what_export_produces() -> None:
    assert (GOLDEN / "vectors.txt").read_text() == V.export_text()
    assert V.export_text() == V.export_text()


def test_vectors_cover_the_required_cases() -> None:
    frames = [M.parse_line(ln)[1] for ln in VECTORS]
    types = {f["type"] for f in frames}
    assert types >= {0, 1, 2, 3, 4, 5, 16, 31}
    assert 6 not in types
    texts = [f for f in frames if f["type"] == 0]
    assert {f["to"].partition(":")[0] for f in texts} == {"all", "group", "call", "tag", "service"}
    assert {f["kind"] for f in texts} == {0, 1, 2, 3}
    assert any(f["text"] == b"" for f in texts)
    assert any(len(f["text"]) == M.TEXT_MAX for f in texts)
    hdr = [f for f in frames if f["type"] <= 4 or f["type"] >= 16]
    assert {len(f["relays"]) for f in hdr} >= {0, 15}
    assert any((f["id"] & 0x3FF) > 999 for f in hdr)
    assert any(f["targeted"] for f in hdr)
    assert {110, 100, 0} <= {f["ssid"] for f in hdr}
    pos = [f["fields"] for f in frames if f["type"] == 1]
    for k, bits, off in M.FIELDS:
        vals = [fl[k] for fl in pos if k in fl]
        assert vals, k
        if k in ("R", "K", "Y", "V"):
            continue
        assert -off in vals and (1 << bits) - 1 - off in vals, k
    assert any(f["lat"] == -540000 for f in frames if f["type"] == 1)
    assert any(f["lon"] == 1080000 for f in frames if f["type"] == 1)
    assert any(f["gw"] for f in frames if f["type"] == 2)
    assert any(len(f["entries"]) == 8 for f in frames if f["type"] == 3)
    assert any(f["id"] > 0xFFF for f in frames if f["type"] == 5)


def test_fixed_length_frames_reject_truncation_and_extension() -> None:
    n = 0
    for line in HAND + VECTORS:
        data, frame = M.parse_line(line)
        if not 1 <= frame["type"] <= 5:
            continue
        for cut in range(len(data)):
            with pytest.raises(M.FrameError):
                M.decode(data[:cut])
        for extra in (b"\x00", b"\xff", b"\x61"):
            with pytest.raises(M.FrameError):
                M.decode(data + extra)
        n += 1
    assert n >= 100


def test_random_bytes_that_decode_encode_back_identically() -> None:
    rng = random.Random(5)
    seeds = [M.parse_line(ln)[0] for ln in HAND + VECTORS]
    accepted = 0
    for i in range(30000):
        if i % 3 == 0:
            data = bytes([0x80 | rng.randrange(32)]) + bytes(
                rng.getrandbits(8) for _ in range(rng.randrange(0, 40))
            )
        else:
            b = bytearray(rng.choice(seeds))
            for _ in range(rng.randint(1, 3)):
                b[rng.randrange(len(b))] = rng.getrandbits(8)
            data = bytes(b)
        try:
            frame = M.decode(data)
        except M.FrameError:
            continue
        accepted += 1
        assert M.encode(frame) == data
    assert accepted >= 3000


def test_hash_vectors_of_the_sheet() -> None:
    assert M.call_hash("DK5EN", 98) == 0x9B5C
    assert M.call_hash("DK5EN", 98, 1) == 0x9930
    assert M.call_hash("DK5EN", 1) == 0x85F5
    assert M.call_hash("DK5EN", 101) == 0x85F5  # DK5EN-01
    assert M.call_hash("DK5EN", 14) == 0x9B48
    assert M.call_hash("DK5EN", 0) == M.call_hash("DK5EN", 110) == M.call_hash("DK5EN", 100)


@pytest.mark.parametrize(
    ("text", "base", "code"),
    [("DK5EN", "DK5EN", 0), ("DK5EN-98", "DK5EN", 98), ("DK5EN-1", "DK5EN", 1), ("DK5EN-01", "DK5EN", 101),
     ("DK5EN-00", "DK5EN", 100), ("DK5EN-09", "DK5EN", 109), ("DK5EN-0", "DK5EN", 110), ("Q0ABC-10", "Q0ABC", 10)],
)  # fmt: skip
def test_call_parse_format(text: str, base: str, code: int) -> None:
    assert M.call_parse(text) == (base, code)
    assert M.call_format(base, code) == text


@pytest.mark.parametrize(
    "text",
    ["", "DK5EN-", "DK5EN--1", "DK5EN-100", "DK5EN-000", "dk5en", "-1", "ABCDEFGHIJ", "Q0ABC-1x"],
)
def test_call_parse_rejects(text: str) -> None:
    with pytest.raises(M.FrameError):
        M.call_parse(text)


def test_call_format_rejects_bad_code() -> None:
    for code in (111, 127, -1):
        with pytest.raises(M.FrameError):
            M.call_format("Q0ABC", code)


def test_encoder_rejects_what_the_decoder_rejects() -> None:
    base = M.parse_line(HAND[1])[1]
    for patch in (
        {"id": 1000}, {"id": 1 << 32}, {"hop": 8, "targeted": 0}, {"hop": 3, "targeted": 1, "relays": [1]},
        {"ssid": 111}, {"call": ""}, {"call": "Q" * 10}, {"call": "q0abc"}, {"to": "group:0"}, {"to": "call:Q0ABC:111"},
        {"to": "service:Q0ABC"}, {"to": "tag:a"}, {"text": b"x" * 196}, {"kind": 1, "text": b""}, {"ackreq": 2},
        {"to": "all", "ackreq": 1}, {"relays": [0] * 16}, {"server": 2},
    ):  # fmt: skip
        with pytest.raises(M.FrameError):
            M.encode(base | patch)
    with pytest.raises(M.FrameError):
        M.encode({"type": 0})
    for t in (6, 7, 8, 15, 32, -1):
        with pytest.raises(M.FrameError):
            M.encode({"type": t})


def test_frame_length_limit() -> None:
    f = {"type": 0, "call": "Q" * 9, "ssid": 0, "id": 0, "server": 0, "track": 0, "mesh": 0, "offline": 0,
         "targeted": 0, "hop": 0, "relays": [1] * 15, "to": "all", "ackreq": 0, "kind": 0, "text": b"a" * 195}  # fmt: skip
    assert len(M.encode(f)) <= 255
    with pytest.raises(M.FrameError):
        M.decode(bytes([0x90]) + bytes(255))


def test_text_form_rejects_malformed_lines() -> None:
    line = HAND[0]
    for bad in ("", "nobar", "zz|type=0", line.replace("|type=0", "|type=9"), line + " extra=1", line.replace(" ssid=98", ""),
                line.replace("ssid=98 id=1063", "id=1063 ssid=98")):  # fmt: skip
        with pytest.raises(M.FrameError):
            M.parse_line(bad)


# ---------------------------------------------------------------- exporter and conversion


def test_corpus_out_inside_repo_is_refused(tmp_path: Path) -> None:
    for inside in (V.REPO / "frames.txt", V.REPO / "tools" / "x" / "frames.txt", V.REPO):
        with pytest.raises(SystemExit):
            V.main(["corpus", str(tmp_path), "--out", str(inside)])
    assert not (V.REPO / "frames.txt").exists()
    assert V.check_out_path(tmp_path / "f.txt") == (tmp_path / "f.txt").resolve()


def test_corpus_out_is_written_with_mode_600(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    log = tmp_path / "in.log"
    log.write_text("")
    out = tmp_path / "frames.txt"
    assert V.main(["corpus", str(log), "--out", str(out)]) == 0
    assert out.stat().st_mode & 0o777 == 0o600
    assert "frame lines written: 0" in capsys.readouterr().out


def _mc4(kind: str, ftype: str, **kw: object) -> Frame:
    f = Frame("MH", "MH-LoRa", 50, ftype, kw.pop("msg_id", 0x11223007), kind=kind)  # type: ignore[arg-type]
    f.path = ("DK5EN-98",)
    f.dest = "*"
    f.hop = 3
    for k, v in kw.items():
        setattr(f, k, v)
    return f


def test_convert_text_group_and_ack_request() -> None:
    f = _mc4(
        KIND_TXT, ":", dest="Q0ABC-5", payload="hello{007", path=("DK5EN-98", "Q1XYZ"), flag_m=1
    )
    fr = V.convert(f)
    assert fr["to"] == "call:Q0ABC:5" and fr["ackreq"] == 1 and fr["text"] == b"hello"
    assert fr["id"] == 0x11223007 and fr["relays"] == [M.call_hash("Q1XYZ", 0)] and fr["mesh"] == 1
    g = V.convert(_mc4(KIND_TXT, ":", dest="232", payload="hi{007"))
    assert g["to"] == "group:232" and g["ackreq"] == 0 and g["text"] == b"hi{007"
    s = V.convert(_mc4(KIND_TXT, ":", dest="QSERVICE-1", payload="x"))
    assert s["to"] == "service:QSERVICE-1"


def test_convert_text_ack_and_gateway_ack() -> None:
    f = _mc4(KIND_TXT_ACK, ":", dest="Q0ABC", payload="Q0ABC    :ack012")
    assert V.convert(f)["type"] == 4
    a = _mc4(KIND_ACK, "A", acked_id=0x00012007, path=())
    assert V.convert(a) == {"type": 5, "hop": 3, "id": 0x12007}
    for acked in (0, 1000, 0x123456FF, 0xFFFFFFFF):
        assert V.convert(_mc4(KIND_ACK, "A", acked_id=acked, path=()))["id"] == acked
    with pytest.raises(V.NotConvertible):
        V.convert(_mc4(KIND_ACK, "A", acked_id=-1, path=()))


def test_convert_clamps_hop_and_reads_via_lists() -> None:
    assert V.convert(_mc4(KIND_TXT, ":", dest="*", payload="x", hop=9))["hop"] == 7
    fr = V.convert(_mc4(KIND_TXT, ":", dest="DB0XYZ,DK5EN-14", payload="x"))
    assert fr["to"] == "call:DK5EN:14"
    assert (
        V.convert(_mc4(KIND_POS, "!", dest="DB0XYZ,*", payload="4812.34N\\01012.34E>"))["type"] == 1
    )
    hey = _mc4(KIND_HEY, "@", dest="A,B,HG", payload="R4;3, 101, -9;", hw=43, fw=41, fw_sub="a")
    assert V.convert(hey)["gw"] == 1
    assert V.convert(hey)["reports"] == [(3, 101, -9)]
    uv = V.convert(_mc4(KIND_POS, "!", payload="4812.34N\\01012.34E>/B=090/S=5.3"))
    assert uv["fields"] == {"B": 90, "S": 53}
    with pytest.raises(V.NotConvertible, match="pos_unparsable"):
        V.convert(_mc4(KIND_POS, "!", payload="4812.34N\\01012.34E>/S=5"))


def test_convert_reasons_name_no_content() -> None:
    cases = [
        (_mc4(KIND_TXT, ":", dest="q0abc", payload="x"), "dest_form"),
        (_mc4(KIND_TXT, ":", dest="0", payload="x"), "group_range"),
        (_mc4(KIND_TXT, ":", dest="*", payload="x" * 300), "text_length"),
        (_mc4(KIND_ACK, "A", acked_id=5, path=(), hop=9), "hop_above_7"),
        (_mc4(KIND_TXT, ":", dest="*", payload="x", path=("q0abc",)), "sender_call"),
        (_mc4(KIND_AT_OTHER, "@", dest="XY", payload="x"), "at_other"),
        (_mc4(KIND_POS, "!", dest="*", payload="garbage"), "pos_unparsable"),
        (_mc4(KIND_HEY, "@", dest="H", payload="garbage"), "hey_form"),
    ]
    for f, why in cases:
        with pytest.raises(V.NotConvertible, match=why):
            V.convert(f)


def test_convert_position_hey_and_hn() -> None:
    pos = _mc4(
        KIND_POS, "!", payload="4812.34N\\01012.34E>Q0ABC test#Name/B=090/T=21.5/R=232;5;/V=3"
    )
    fr = V.convert(pos)
    assert fr["fields"] == {"B": 90, "T": 215, "R": [232, 5], "V": 2}
    assert fr["comment"] == b"Q0ABC test" and fr["name"] == b"Name" and fr["sym"] == "\\>"
    hey = _mc4(KIND_HEY, "@", dest="HG", payload="R4;3,101,-9;88,7;", hw=43, fw=41, fw_sub="a")
    h = V.convert(hey)
    assert (
        h["gw"] == 1
        and h["ncnt"] == 4
        and h["reports"] == [(3, 101, -9), (None, 88, 7)]
        and h["sub"] == 0x61
    )
    hn = _mc4(KIND_AT_OTHER, "@", dest="HN", payload="R20;N3+;Q0ABC,-14;Q1XYZ,6;Q0ABC-1,2;", hop=0)
    n = V.convert(hn)
    assert n["heard"] == 20 and n["trunc"] == 1 and [e[1] for e in n["entries"]] == [-14, 6, 2]
    with pytest.raises(V.NotConvertible):
        V.convert(_mc4(KIND_AT_OTHER, "@", dest="HN", payload="R20;N3;Q0ABC,-14;", hop=0))
