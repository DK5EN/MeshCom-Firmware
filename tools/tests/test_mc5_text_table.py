"""MeshCom 5 text table (campaign MC5-CODEC-01): src/mc5_text_table.h and the Python reference codec.

The tests read the header and test/golden/mc5/text.txt only; the private training corpus is not needed.
"""

from __future__ import annotations

import random
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "tools"))

import lora_corpus.mc5_text_table as mt  # noqa: E402
from lora_corpus.encoders.text import ArithDecoder, ArithEncoder, BitReader, BitWriter  # noqa: E402

TABLE = mt.read_header()


def raw_roundtrip(data: bytes) -> bytes:
    """Encode without the shorter-than-plain rule and decode again."""
    bw = BitWriter()
    enc = ArithEncoder(bw)
    prev = mt.BOS
    for s in (*data, mt.EOS):
        mt._put(TABLE, enc, prev, s)
        prev = s
    enc.finish()
    dec = ArithDecoder(BitReader(bw.finish()))
    out = bytearray()
    prev = mt.BOS
    while True:
        s = mt._get(TABLE, dec, prev)
        if s == mt.EOS:
            return bytes(out)
        out.append(s)
        prev = s


def test_table_parses_and_fits() -> None:
    t = TABLE
    assert t.const_bytes() <= mt.SIZE_LIMIT
    assert t.const_bytes() >= 4000  # a table of this model is about 5 KB
    n = len(t.key)
    assert len(t.start) == n + 2
    assert len(t.eos) == len(t.esc) == n + 1
    assert len(t.sym) == len(t.freq) == t.start[-1]
    assert len(t.o0) == 257
    assert t.o0_total == sum(t.o0)
    assert t.key == sorted(set(t.key))
    assert all(0 <= k < 256 for k in t.key)
    assert all(0 <= s < 256 for s in t.sym)


def test_cumulative_values_strictly_increase() -> None:
    t = TABLE
    assert t.start[0] == 0
    assert all(a <= b for a, b in zip(t.start, t.start[1:], strict=False))
    for slot in range(len(t.key) + 1):
        freqs = [t.eos[slot], *t.freq[t.start[slot] : t.start[slot + 1]], t.esc[slot]]
        assert t.esc[slot] >= 1
        assert all(0 <= f <= 255 for f in freqs)
        body = freqs[1:] if t.eos[slot] == 0 else freqs
        assert all(f >= 1 for f in body)  # an empty interval would make a symbol uncodable
        assert t.slot_total(slot) < 1 << 16
        syms = t.sym[t.start[slot] : t.start[slot + 1]]
        assert len(syms) == len(set(syms))
    assert all(1 <= f <= 255 for f in t.o0)
    assert t.o0_total < 1 << 16


def test_header_parser_reads_the_flat_arrays() -> None:
    text = (REPO / "src" / "mc5_text_table.h").read_text()
    assert "DO NOT EDIT" in text and "breaks compatibility" in text
    assert "static const uint8_t kMc5Sym[" in text and "kMc5O0Total" in text


def test_text_txt_is_reproduced() -> None:
    rows = [
        ln
        for ln in (REPO / "test" / "golden" / "mc5" / "text.txt").read_text().splitlines()
        if ln and not ln.startswith("#")
    ]
    assert len(rows) >= 50
    coded_rows = 0
    for ln in rows:
        c, _, x = ln.partition("|")
        text = bytes.fromhex(x)
        if c == "-":
            assert mt.pack(text) == b""
            continue
        coded_rows += 1
        assert mt.pack(text) == bytes.fromhex(c)
        assert mt.unpack(bytes.fromhex(c)) == text
    assert coded_rows >= 30
    assert mt.golden_lines() == rows


def test_all_256_bytes_codable_in_every_context() -> None:
    assert raw_roundtrip(bytes(range(256))) == bytes(range(256))
    assert raw_roundtrip(b"") == b""
    for p in range(256):
        msg = b"".join(bytes([p, b]) for b in range(256))
        assert raw_roundtrip(msg) == msg


def test_text_limit_195() -> None:
    assert mt.unpack(mt.pack(b"en " * 65)) == b"en " * 65
    assert mt.pack(b"en " * 65 + b"e") == b""
    assert mt.unpack(b"\x28", cap=1000) is None  # one coded byte, 293 bytes of text


def test_training_drops_what_fewer_than_five_senders_wrote() -> None:
    msgs = [(f"S{i}", b"ab") for i in range(5)] + [(f"S{i}", b"ac") for i in range(4)] + [("S0", b"ad")] * 100
    t = mt.train(msgs, min_senders=5)
    slot = t.key.index(ord("a")) + 1
    assert bytes(t.sym[t.start[slot] : t.start[slot + 1]]) == b"b"
    assert ord("c") not in t.key and ord("d") not in t.key
    assert t.o0[ord("c")] == t.o0[ord("d")] == t.o0[ord("z")] == 1


def test_random_round_trip_and_rejects() -> None:
    rnd = random.Random(11)
    for _ in range(300):
        text = bytes(rnd.choice(b"abc de\xc3\xa4,.") for _ in range(rnd.randrange(1, 120)))
        c = mt.pack(text)
        if c:
            assert 0 < len(c) < len(text) and c[-1] != 0
            assert mt.unpack(c) == text
            assert mt.unpack(c, cap=len(text) - 1) is None
            assert mt.pack(text, cap=len(c) - 1) == b""
    assert mt.unpack(b"") is None
    assert mt.unpack(b"\x12\x00") is None
