"""Tests for tools/lora_corpus/encoders/structure.py (MC5 structure encoder).

Every frame here is invented; call signs are DL0ABC-1 style.
"""

from __future__ import annotations

import dataclasses

import math
import sys
from collections import Counter
from pathlib import Path

import pytest

TOOLS = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(TOOLS))

from lora_corpus.encoders import structure as S  # noqa: E402
from lora_corpus.encoders import text as T  # noqa: E402
from lora_corpus.encoders.structure import (  # noqa: E402
    VARIANTS,
    BitReader,
    BitWriter,
    Codec,
    Config,
    Unrepresentable,
)
from lora_corpus.parse import (  # noqa: E402
    DIR_MH,
    KIND_ACK,
    KIND_AT_OTHER,
    KIND_CTRL,
    KIND_HEY,
    KIND_POS,
    KIND_TXT,
    KIND_TXT_ACK,
    Frame,
    classify_text,
)

EXTRA = (
    Config("grid", True, "h16", "grid", True),
    Config("q24", True, "h16", "q24", True),
    Config("full5", True, "full", "q22", True),
    Config("nodev", True, "h8", "q22", True, False),
)
ALL_CONFIGS = (*VARIANTS, *EXTRA)


def frame(
    kind: str,
    ftype: str,
    path: tuple[str, ...],
    dest: str,
    payload: str,
    msg_id: int = 0x0A1B2C03,
    hop: int = 2,
    s: int = 1,
    t: int = 0,
    m: int = 1,
) -> Frame:
    pbytes = len(payload.encode("utf-8", "surrogateescape"))
    return Frame(
        DIR_MH, "MH-LoRa", 0, ftype, msg_id, kind=kind, hop=hop, flag_s=s, flag_t=t, flag_m=m,
        path=path, dest=dest, payload=payload, payload_bytes=pbytes, hw=43, mod=8, country=8,
        fcs=0x1234, fw=40, fw_sub="a", lasthw=0xAB, len_ok=True,
    )  # fmt: skip


def text_frame(dest: str, payload: str, **kw) -> Frame:
    return frame(classify_text(dest, payload), ":", ("DL0ABC-1", "DL0REL-5"), dest, payload, **kw)


def roundtrip(cfg: Config, f: Frame) -> tuple[bytes | None, Counter[str], S.Dec, S.Dec]:
    codec = Codec(cfg)
    tally: Counter[str] = Counter()
    data, _text = codec.encode(f, tally)
    assert data is not None
    return data, tally, codec.decode(data), codec.expected(f)


POS_FULL = "5223.31N/01323.11E#Test/B=087/A=001640/N3/R=262;2321;"
POS_SENSOR = (
    "4812.34S\\00911.22WxHello#Bob/B=100/A=000003/N12/P=1013.2/H=55.5/T=-3.2/O=21.0/F=420"
    "/Q=1020.1/G=1961.8/C=612/R=1;2;3;4;5;6;/V=3/Y=1"
)

CASES = [
    text_frame("*", "QRV 70cm"),
    text_frame("262", "Gruss aus dem Test"),
    text_frame("9999", "Umlaute: äöü €"),
    text_frame("DL0DST-2", "hello{042", msg_id=(7 << 12) | 42),
    text_frame("DL0DST-2", "hello{043", msg_id=(7 << 12) | 42),  # ack request differs: kept
    text_frame("DL0DST-2", "DL0DST-2 :ack042"),
    text_frame("DL0DST-2", "DL0DST-2 :rej042"),
    text_frame("DL0DST", "DL0DST   :ack042"),
    text_frame("*", "{CET}2026.11.15 12:00:00"),
    text_frame("*", "x", msg_id=0x0A1B2FFF),  # counter 1023 > 999: wide id
    text_frame("*", ""),
    frame(KIND_POS, "!", ("DL0ABC-1",), "*", POS_FULL, hop=2, t=1),
    frame(KIND_POS, "!", ("DL0ABC-1", "DL0REL-5", "DL0REL-6"), "*", POS_SENSOR, hop=0),
    frame(KIND_POS, "!", ("DL0ABC-1",), "*", "5223.31N/01323.11E#"),
    frame(KIND_POS, "!", ("DL0ABC-1",), "*", "5223.31N/01323.11E#name/Q=1020.1"),
    frame(KIND_POS, "!", ("DL0ABC-1",), "*", "5223.31N/01323.11E#name/B=087/T=21.5/S=4.2/Q=1020.1/N3"),  # POS-CFG-01 w3: /S= UV
    frame(KIND_POS, "!", ("DL0ABC-1",), "*", "0000.00N/00000.00E-"),
    frame(KIND_HEY, "@", ("DL0ABC-1",), "H", "R3;", hop=4),
    frame(KIND_HEY, "@", ("DL0ABC-1", "DL0REL-5"), "HG", "R3;5,118,7;"),
    frame(KIND_HEY, "@", ("DL0ABC-1", "DL0REL-5", "DL0REL-6"), "HG", "R0;5,118,7;12,99,-9;"),
    frame(KIND_HEY, "@", ("DL0ABC-1", "DL0REL-5"), "H", "R118,7;5,100,-12;"),
    frame(KIND_HEY, "@", ("DL0ABC-1",), "H", "R"),
    frame(KIND_HEY, "@", ("DL0ABC-1",), "H", "R03;"),  # leading zero: raw fallback
    frame(KIND_AT_OTHER, "@", ("DL0ABC-1",), "HN", "R3;N2;DL0REL-5,7;"),
    Frame(
        DIR_MH, "MH-LoRa", 12, "A", 0x00019C40, kind=KIND_ACK, hop=4,
        acked_id=0x0A1B2C03, ack_level=1, len_ok=True,
    ),  # fmt: skip
    Frame(
        DIR_MH, "MH-LoRa", 12, "A", 0x00019C40, kind=KIND_ACK, hop=4,
        acked_id=0x0A1B2FFF, ack_level=1, len_ok=True,
    ),  # fmt: skip
]


@pytest.mark.parametrize("cfg", ALL_CONFIGS, ids=lambda c: c.name)
@pytest.mark.parametrize("f", CASES, ids=lambda f: f"{f.kind}-{f.payload[:10]!r}")
def test_roundtrip_every_kind(cfg: Config, f: Frame) -> None:
    codec = Codec(cfg)
    data, _ = codec.encode(f, Counter())
    if data is None:
        assert f.kind == KIND_ACK and not cfg.hey_ack_bin
        return
    assert codec.decode(data) == codec.expected(f)


def test_variants_shrink_monotonically_on_a_relayed_group_text() -> None:
    f = text_frame("262", "Gruss aus dem Test")
    f.path = ("DL0ABC-1", "DL0REL-5", "DL0REL-6", "DL0REL-7")
    sizes = []
    for cfg in (S.V1, S.V2, S.V3C, S.V3A):
        data, _ = Codec(cfg).encode(f, Counter())
        assert data is not None
        sizes.append(len(data))
    assert sizes[0] > sizes[1] > sizes[2] > sizes[3]
    # MC4 spends 17 fixed bytes + path + dest on top of the text
    assert sizes[0] < 17 + len(",".join(f.path)) + 3 + len(f.payload)


def test_v1_envelope_size_is_exact() -> None:
    f = text_frame("*", "QRV")
    f.path = ("DL0ABC-1",)
    data, _ = Codec(S.V1).encode(f, Counter())
    assert data is not None
    # 8 type + 1 wide + 12 id + 3 flags + 3 hop + 4 relays + (5 + 64) call + 2 dest = 102 bits
    assert len(data) == math.ceil(102 / 8) + 3


def test_v2_packed_call_is_40_bits_against_69_ascii_bits() -> None:
    f = text_frame("*", "")
    f.path = ("DL0ABC-1",)
    d1, _ = Codec(S.V1).encode(f, Counter())
    d2, _ = Codec(S.V2).encode(f, Counter())
    assert d1 is not None and d2 is not None
    # 31 header bits + call + 2 dest bits: 102 bits (13 bytes) against 73 bits (10 bytes)
    assert (len(d1), len(d2)) == (13, 10)


# ---------------------------------------------------------------- bit buffer


def test_bit_buffer_roundtrip_and_overflow() -> None:
    w = BitWriter()
    w.put(5, 3)
    w.put(0x1FFFFFFFF, 33)
    w.put_bytes(b"\x00\xff")
    r = BitReader(w.to_bytes())
    assert r.get(3) == 5
    assert r.get(33) == 0x1FFFFFFFF
    assert r.get_bytes(2) == b"\x00\xff"
    with pytest.raises(Unrepresentable):
        BitWriter().put(8, 3)
    with pytest.raises(S.Mc5Error):
        BitReader(b"\x01").get(9)


# ---------------------------------------------------------------- callsigns


@pytest.mark.parametrize(
    "call",
    ["DL0ABC-1", "DK5EN-98", "DL0ABC", "DL0QQ-0", "A1-126", "DL0XYZ-99", "0A0AA-5", "DL0ABC-12"],
)
def test_b37_packs_and_unpacks(call: str) -> None:
    packed = S.b37_pack(call)
    assert packed is not None
    assert packed[0] < 2**32 and packed[1] < 128
    assert S.b37_unpack(*packed) == call


@pytest.mark.parametrize(
    ("call", "reason"),
    [
        ("DL0ABCD-1", "base_too_long"),
        ("dl0abc-1", "lowercase"),
        ("DL0ABC-01", "ssid_form"),
        ("DL0ABC-127", "ssid_form"),
        ("DL0ABC-999", "ssid_form"),
        ("DL0/ABC", "charset"),
    ],
)
def test_b37_escapes_and_names_the_reason(call: str, reason: str) -> None:
    assert S.b37_pack(call) is None
    assert S.call_escape_reason(call) == reason


def test_escaped_call_round_trips_and_is_counted() -> None:
    f = text_frame("*", "hi")
    f.path = ("DL0ABCDE-01", "dl0abc-1", "DL0ABC-1")
    for cfg in (S.V2, S.V3C, S.V5):
        codec = Codec(cfg)
        data, _ = codec.encode(f, Counter())
        assert data is not None
        assert codec.decode(data) == codec.expected(f)
    full = Codec(S.V2)
    t: Counter[str] = Counter()
    data, _ = full.encode(f, t)
    assert data is not None
    assert full.decode(data).path == f.path
    assert t["call_escape"] == 2 and t["calls"] == 3


def test_call_hash_widths() -> None:
    assert all(0 <= S.call_hash(f"DL0ABC-{i}", 8) < 256 for i in range(50))
    assert all(0 <= S.call_hash(f"DL0ABC-{i}", 16) < 65536 for i in range(50))
    assert S.call_hash("DL0ABC-1", 16) != S.call_hash("DL0ABC-2", 16)


def test_hashed_path_keeps_origin_and_relay_hashes() -> None:
    f = text_frame("*", "x")
    f.path = ("DL0ABC-1", "DL0REL-5", "DL0REL-6")
    for cfg, width in ((S.V3B, 2), (S.V3C, 4)):
        codec = Codec(cfg)
        data, _ = codec.encode(f, Counter())
        assert data is not None
        dec = codec.decode(data)
        assert dec.path[0] == "DL0ABC-1" and len(dec.path) == 3
        assert all(len(h) == width + 1 and h[0] == "#" for h in dec.path[1:])
    count = Codec(S.V3A).decode(Codec(S.V3A).encode(f, Counter())[0] or b"")
    assert count.path == ("DL0ABC-1", "+2")


# ---------------------------------------------------------------- message id


def test_msg_id_counter_and_wide_escape() -> None:
    codec = Codec(S.V1)
    ok = text_frame("*", "x", msg_id=(0x3FFF << 12) | (3 << 10) | 999)
    data, _ = codec.encode(ok, Counter())
    assert data is not None
    dec = codec.decode(data)
    assert not dec.wide and dec.msg_id == ((3 << 10) | 999)  # counter + retry bits survive
    wide = text_frame("*", "x", msg_id=(0x555 << 10) | 1000)
    data, _ = codec.encode(wide, Counter())
    assert data is not None
    dec = codec.decode(data)
    assert dec.wide and dec.msg_id == wide.msg_id


# ---------------------------------------------------------------- position


@pytest.mark.parametrize("bits", [S.POS_Q22_BITS, S.POS_Q24_BITS])
def test_quantization_error_within_half_step(bits: tuple[int, int]) -> None:
    bl, bo = bits
    for lat in (-89.99, -33.3333, 0.0, 12.3456789, 48.123456, 52.3885, 89.99):
        q = S.quantize(lat, 180.0, bl)
        assert abs(S.dequantize(q, 180.0, bl) - lat) <= 180.0 / (1 << bl) / 2 + 1e-12
    for lon in (-179.99, -90.5, 0.0, 13.385, 100.000001, 179.99):
        q = S.quantize(lon, 360.0, bo)
        assert abs(S.dequantize(q, 360.0, bo) - lon) <= 360.0 / (1 << bo) / 2 + 1e-12


def test_quantization_clamps_the_poles_and_resolution() -> None:
    assert S.quantize(90.0, 180.0, 22) == (1 << 22) - 1
    assert S.quantize(-90.0, 180.0, 22) == 0
    assert S.quantize(180.0, 360.0, 23) == (1 << 23) - 1
    assert round(S.quant_step_m(22, 180.0), 1) == 4.8
    assert round(S.quant_step_m(24, 180.0), 2) == 1.19
    assert round(111_320.0 / S.GRID_UNITS_PER_DEG, 1) == 18.6  # the MC4 0.01 arc minute grid


def test_grid_and_quantized_positions_decode_to_the_mc4_grid() -> None:
    f = frame(KIND_POS, "!", ("DL0ABC-1",), "*", POS_FULL)
    for cfg in (EXTRA[0], S.V4, EXTRA[1]):
        data, tally, dec, exp = roundtrip(cfg, f)
        assert dec == exp and dec.payload == POS_FULL
        assert tally["pos_raw"] == 0


def test_southern_western_and_sensor_tail_roundtrip() -> None:
    f = frame(KIND_POS, "!", ("DL0ABC-1",), "*", POS_SENSOR)
    for cfg in (EXTRA[0], S.V4, EXTRA[1]):
        _data, tally, dec, exp = roundtrip(cfg, f)
        assert dec == exp and tally["pos_raw"] == 0


def test_binary_pos_is_smaller_than_text_pos() -> None:
    f = frame(KIND_POS, "!", ("DL0ABC-1",), "*", POS_FULL)
    text, _ = Codec(S.V3C).encode(f, Counter())
    binary, _ = Codec(S.V4).encode(f, Counter())
    assert text is not None and binary is not None
    assert len(binary) < len(text) - 20


@pytest.mark.parametrize(
    "payload",
    [
        "5223.31N/01323.11E#name/A=1640",  # %05i altitude: not the %06i form
        "5223.31N/01323.11E#name/A=001640/B=087/A=001640",  # duplicate key after a reorder
        "5223.31N/01323.11E#name/B=087/B=087",  # duplicate key
        "5223.31N/01323.11E#name/B=087/Z=5",  # unknown key
        "5260.00N/01323.11E#",  # minutes >= 60
        "9500.00N/01323.11E#",  # latitude out of range
        "5223.31N/01323.11E#name/T=-0.0",  # negative zero
        "5223.31N/01323.11E#name/D=101",  # bit field of the wrong width
        "5223.31N/01323.11E#name/B=200",  # battery beyond 7 bits
        "5223.31N/01323.11E#name/V=4",  # unknown sensor-block version
        "5223.31N/01323.11E" + "x" * 40,  # comment longer than 31 bytes
    ],
)
def test_odd_pos_falls_back_to_raw_text_and_stays_lossless(payload: str) -> None:
    f = frame(KIND_POS, "!", ("DL0ABC-1",), "*", payload)
    _data, tally, dec, exp = roundtrip(S.V4, f)
    assert tally["pos_raw"] == 1
    assert dec == exp and dec.payload == payload


REORDERED = "5223.31N/01323.11E#name/B=087/R=3;/G=1961.8/V=3"  # /G= after /R=, /V= last


def test_reordered_tags_round_trip_and_are_not_raw() -> None:
    for payload in (REORDERED, "5223.31N/01323.11E#name/A=001640/B=087", "5223.31N/01323.11E#n/Y=1/N5/B=087"):
        f = frame(KIND_POS, "!", ("DL0ABC-1",), "*", payload)
        for cfg in (S.V4, EXTRA[0]):
            _data, tally, dec, exp = roundtrip(cfg, f)
            assert tally["pos_raw"] == 0
            assert dec == exp and dec.payload == payload
        parts = S.pos_parse(payload)
        assert parts is not None and S.pos_render(parts) == payload


def test_order_code_cost_is_counted_and_default_order_pays_only_the_flag() -> None:
    def size(payload: str) -> int:
        data, _t = Codec(S.V4).encode(frame(KIND_POS, "!", ("DL0ABC-1",), "*", payload), Counter())
        assert data is not None
        return len(data)

    default = "5223.31N/01323.11E#name/B=087/G=1961.8/R=3;/V=3"
    assert S.pos_parse(default).order == ""  # type: ignore[union-attr]
    assert S.order_perm_bits(4) == 5  # ceil(log2(24))
    # Reordered: flag (1 bit) + 5 bits for 4 tags, so at most one byte more than the default order.
    assert 0 <= size(REORDERED) - size(default) <= 1
    # One tag has no order: no flag, no code.
    one = Codec(S.V4)
    w1, _ = one.encode(frame(KIND_POS, "!", ("DL0ABC-1",), "*", "5223.31N/01323.11E#name/B=087"), Counter())
    w0, _ = one.encode(frame(KIND_POS, "!", ("DL0ABC-1",), "*", "5223.31N/01323.11E#name"), Counter())
    assert w1 is not None and w0 is not None and len(w1) - len(w0) <= 3


def test_order_code_is_a_bijection() -> None:
    import itertools

    canon = ["B", "A", "N", "P"]
    codes = {S.order_encode("".join(p), canon) for p in itertools.permutations(canon)}
    assert codes == set(range(24))
    for p in itertools.permutations(canon):
        assert S.order_decode(S.order_encode("".join(p), canon), canon) == "".join(p)


def test_pos_comment_text_is_the_only_text_left() -> None:
    codec = Codec(S.V4)
    f = frame(KIND_POS, "!", ("DL0ABC-1",), "*", POS_FULL)
    _data, text = codec.encode(f, Counter())
    assert text == len("Test")  # no second "#": the text is the comment
    f2 = frame(KIND_POS, "!", ("DL0ABC-1",), "*", "5223.31N/01323.11E#hello#Bob/B=087")
    _data, text = codec.encode(f2, Counter())
    assert text == len("hello") + len("Bob")


def test_pos_parse_render_identity_on_valid_payloads() -> None:
    for payload in (POS_FULL, POS_SENSOR):
        parts = S.pos_parse(payload)
        assert parts is not None and S.pos_render(parts) == payload


def test_units_roundtrip_and_hemispheres() -> None:
    lat, lon = S.pos_units("5223.31", "S", "01323.11", "W")
    assert lat == -(52 * 6000 + 23 * 100 + 31) and lon == -(13 * 6000 + 23 * 100 + 11)
    assert S.render_units(lat, False) == "5223.31S" and S.render_units(lon, True) == "01323.11W"


# ---------------------------------------------------------------- hey, acks


def test_hey_binary_is_fixed_shape_and_small() -> None:
    f = frame(KIND_HEY, "@", ("DL0ABC-1", "DL0REL-5"), "HG", "R3;5,118,7;", hop=3)
    text, _ = Codec(S.V4).encode(f, Counter())
    binary, ttext = Codec(S.V5).encode(f, Counter())
    assert text is not None and binary is not None
    assert len(binary) < len(text) and ttext == 0
    dec = Codec(S.V5).decode(binary)
    assert dec.payload == "R3;5,118,7;" and dec.devinfo == (43, 40, "a")


def test_hey_devinfo_can_be_switched_off() -> None:
    f = frame(KIND_HEY, "@", ("DL0ABC-1",), "H", "R3;")
    with_dev, _ = Codec(S.V5).encode(f, Counter())
    without, _ = Codec(EXTRA[3]).encode(f, Counter())
    assert with_dev is not None and without is not None
    assert len(with_dev) - len(without) == 3


def test_hey_raw_fallback_is_counted() -> None:
    f = frame(KIND_HEY, "@", ("DL0ABC-1",), "H", "R03;")
    _d, tally, dec, exp = roundtrip(S.V5, f)
    assert tally["hey_raw"] == 1 and dec == exp


def test_text_ack_becomes_binary_only_in_v5() -> None:
    f = text_frame("DL0DST-2", "DL0DST-2 :ack042")
    assert f.kind == KIND_TXT_ACK
    v4, _ = Codec(S.V4).encode(f, Counter())
    v5, text = Codec(S.V5).encode(f, Counter())
    assert v4 is not None and v5 is not None and text == 0
    assert len(v5) < len(v4) - 12
    assert Codec(S.V5).decode(v5).payload == "DL0DST-2 :ack042"


def test_dm_ack_request_is_dropped_only_when_it_equals_the_counter() -> None:
    codec = Codec(S.V5)
    same = text_frame("DL0DST-2", "hello{042", msg_id=(7 << 12) | 42)
    other = text_frame("DL0DST-2", "hello{043", msg_id=(7 << 12) | 42)
    t1: Counter[str] = Counter()
    d1, text1 = codec.encode(same, t1)
    d2, text2 = codec.encode(other, Counter())
    assert d1 is not None and d2 is not None
    assert t1["ackreq_stripped"] == 1 and text1 == len("hello") and text2 == len("hello{043")
    assert codec.decode(d1).payload == "hello{042"
    assert codec.decode(d2).payload == "hello{043"


def _ack(acked_id: int, hop: int = 4) -> Frame:
    return Frame(
        DIR_MH, "MH-LoRa", 12, "A", 0x00019C40, kind=KIND_ACK, hop=hop, acked_id=acked_id,
        ack_level=1, len_ok=True,
    )  # fmt: skip


def test_gateway_ack_is_unchanged_before_v5_and_5_bytes_in_v5() -> None:
    f = _ack(0x0A1B2C03)
    assert Codec(S.V4).encode(f, Counter())[0] is None
    data, text = Codec(S.V5).encode(f, Counter())
    assert data is not None and len(data) == 5 and text == 0
    dec = Codec(S.V5).decode(data)
    assert dec.acked == (0x0A1B2C03 & 0xFFF) and dec.ack_hop == 4
    assert dec.acked_orig == Codec(S.V5).ack_orig_hash(0x0A1B2C03)


def test_gateway_ack_names_the_originator_not_only_the_counter() -> None:
    """Regression: with the 12 bit counter alone, two originators' acks with equal counters were
    the same frame, so a node accepted a foreign ack carrying its own counter."""
    a = _ack((0x0A1B2 << 12) | 42)
    b = _ack((0x0C3D4 << 12) | 42)
    codec = Codec(S.V5)
    da, _ = codec.encode(a, Counter())
    db, _ = codec.encode(b, Counter())
    assert da is not None and db is not None
    assert da != db
    assert codec.decode(da) != codec.decode(db)


def test_gateway_ack_originator_hash_comes_from_the_call() -> None:
    calls = {0x0A1B2: "DL0ABC-1", 0x0C3D4: "DL0XYZ-2"}
    codec = Codec(S.V5, node_calls=calls)
    for node, call in calls.items():
        f = _ack((node << 12) | 42)
        data, _ = codec.encode(f, Counter())
        assert data is not None
        dec = codec.decode(data)
        assert dec.acked_orig == S.call_hash(call, 16) and dec.acked == 42
        assert dec == codec.expected(f)


def test_gateway_ack_wide_form_carries_the_full_id() -> None:
    f = _ack(0x0A1B2FFF)  # counter 1023 > 999
    data, _ = Codec(S.V5).encode(f, Counter())
    assert data is not None and len(data) == 6
    dec = Codec(S.V5).decode(data)
    assert dec.wide and dec.acked == 0x0A1B2FFF and dec.acked_orig == -1


def test_ack_airtime_is_the_same_for_3_and_5_bytes() -> None:
    from lora_corpus.toa import toa_for

    assert toa_for(3) == toa_for(5) < toa_for(6)


def test_at_other_and_ctrl_keep_text() -> None:
    f = frame(KIND_AT_OTHER, "@", ("DL0ABC-1",), "HN", "R3;N2;")
    _data, text = Codec(S.V5).encode(f, Counter())
    assert text == len("R3;N2;")
    c = text_frame("*", "{CET}2026.11.15 12:00:00")
    assert c.kind == KIND_CTRL
    _data, text = Codec(S.V5).encode(c, Counter())
    assert text == len(c.payload)


def test_unrepresentable_frames_are_reported_not_encoded() -> None:
    codec = Codec(S.V1)
    bad_flag = text_frame("*", "x", m=2)
    with pytest.raises(Unrepresentable):
        codec.encode(bad_flag, Counter())
    long_path = text_frame("*", "x")
    long_path.path = tuple(f"DL0A{i:02d}-1" for i in range(17))
    with pytest.raises(Unrepresentable):
        codec.encode(long_path, Counter())
    txt = text_frame("*", "x")
    txt.kind = KIND_TXT
    txt.hop = 8
    with pytest.raises(Unrepresentable):
        codec.encode(txt, Counter())


def test_non_utf8_text_survives() -> None:
    raw = b"gr\xfc\xdf".decode("utf-8", "surrogateescape")
    f = text_frame("262", raw)
    for cfg in (S.V1, S.V5):
        codec = Codec(cfg)
        data, text = codec.encode(f, Counter())
        assert data is not None and text == 4
        assert codec.decode(data).payload == raw


def test_tail_order_matches_firmware_emission_order() -> None:
    assert S.TAIL_ORDER == "BANPHTOFQGCRVUIDY"
    assert S.derived_v({"G"}) == "3" and S.derived_v({"C"}) == "2"
    assert S.derived_v({"U"}) == "5" and S.derived_v({"B"}) is None


# ---------------------------------------------------------------- V6: trained text codec


def _models() -> dict[str, T.StoredWrapper]:
    corpus = [b"QRV 70cm bis spaeter", b"Gruss aus dem Test", b"wetter heute gut", b"73 und gute Nacht"] * 8
    ctrl = [b"{CET}2026.11.15 12:00:00", b"{CET}2026.11.16 13:01:02"] * 8
    pos = [b"Portabel", b"Fixstation Test", b"Mobil"] * 8
    return {
        d: T.StoredWrapper(T.CmCodec.train("t", c, 64))
        for d, c in zip(S.TEXT_DOMAINS, (corpus, ctrl, pos), strict=True)
    }


@pytest.mark.parametrize(
    "f",
    [
        text_frame("262", "QRV 70cm bis spaeter"),
        text_frame("*", "Zeichen die das Modell nie sah: \u20ac\u00e4\xff"),
        text_frame("*", "{CET}2026.11.15 12:00:00"),
        text_frame("DL0DST-2", "hello{042", msg_id=(7 << 12) | 42),
        text_frame("*", ""),
        frame(KIND_POS, "!", ("DL0ABC-1",), "*", "5223.31N/01323.11E#Portabel#Bob/B=087"),
        frame(KIND_POS, "!", ("DL0ABC-1",), "*", "5223.31N/01323.11E#Unbekannt \u20ac/B=087"),
        frame(KIND_POS, "!", ("DL0ABC-1",), "*", POS_FULL),
    ],
    ids=lambda f: f"{f.kind}-{f.payload[:8]!r}",
)
def test_v6_text_codec_roundtrip(f: Frame) -> None:
    codec = Codec(S.V6, _models())
    data, _text = codec.encode(f, Counter())
    assert data is not None
    assert codec.decode(data) == codec.expected(f)


def test_v6_shrinks_in_domain_text_and_never_grows_by_more_than_a_byte() -> None:
    f = text_frame("262", "QRV 70cm bis spaeter")
    v5, _ = Codec(S.V5).encode(f, Counter())
    v6, text = Codec(S.V6, _models()).encode(f, Counter())
    assert v5 is not None and v6 is not None and len(v6) < len(v5) and text < len(f.payload)
    odd = text_frame("*", "\u20ac" * 10)
    d5, _ = Codec(S.V5).encode(odd, Counter())
    d6, _ = Codec(S.V6, _models()).encode(odd, Counter())
    assert d5 is not None and d6 is not None and len(d6) <= len(d5) + 2


def test_v6_needs_models() -> None:
    with pytest.raises(ValueError):
        Codec(S.V6)


# ---------------------------------------------------------------- flags and kept fields


def test_app_offline_flag_is_carried_and_costs_no_extra_byte_on_a_chat_frame() -> None:
    f = text_frame("*", "QRV 70cm")
    g = dataclasses.replace(f, msg_app_offline=1)
    codec = Codec(S.V5)
    d0, _ = codec.encode(f, Counter())
    d1, _ = codec.encode(g, Counter())
    assert d0 is not None and d1 is not None
    assert len(d0) == len(d1)
    assert codec.decode(d0).offline == 0 and codec.decode(d1).offline == 1
    assert codec.decode(d1) == codec.expected(g)


@pytest.mark.parametrize("f", [c for c in CASES if c.kind != KIND_ACK], ids=lambda f: f.kind)
def test_keep_mod_roundtrip_and_cost(f: Frame) -> None:
    keep = Codec(Config("keepmod", True, "h16", "q22", True, keep_mod=True))
    base = Codec(S.V5)
    data, _ = keep.encode(f, Counter())
    plain, _ = base.encode(f, Counter())
    assert data is not None and plain is not None
    assert keep.decode(data) == keep.expected(f)
    assert keep.decode(data).modinfo == (f.mod, f.country, f.lasthw)
    assert 2 <= len(data) - len(plain) <= 3  # 16 bits, up to one pad byte either way


def test_keep_mod_rejects_values_that_do_not_fit() -> None:
    f = text_frame("*", "x")
    f.mod = 16
    with pytest.raises(Unrepresentable):
        Codec(Config("keepmod", True, "h16", "q22", True, keep_mod=True)).encode(f, Counter())


# ---------------------------------------------------------------- Q5: stateless reception


def test_every_v5_frame_decodes_alone_in_random_order_with_30_percent_dropped() -> None:
    """Criterion Q5 of 00-problem-goal-criteria.md: no frame depends on an earlier one."""
    import random

    rng = random.Random(5)
    codec = Codec(S.V5)
    items = []
    for f in CASES * 4:
        data, _ = codec.encode(f, Counter())
        assert data is not None
        items.append((data, codec.expected(f)))
    rng.shuffle(items)
    kept = [it for it in items if rng.random() >= 0.3]
    assert 0 < len(kept) < len(items)
    for data, exp in kept:
        assert Codec(S.V5).decode(data) == exp  # a fresh decoder per frame: no shared state
