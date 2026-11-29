"""Tests for the short-text codecs (LORA-BYTES-01 wave 2). All strings are invented."""

from __future__ import annotations

import os
import random
import sys
from pathlib import Path

import pytest

TOOLS = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(TOOLS))

from lora_corpus.encoders import text as T  # noqa: E402

TRAIN = [
    b"Hallo zusammen, wie geht es euch heute?",
    b"Guten Morgen, das Wetter ist heute schoen",
    b"73 de DK5EN-99, bis spaeter und danke",
    b"Test 123, hallo zusammen",
    b"QTH Wien, das Wetter ist gut, danke fuer die Info",
    "Grüße aus München, schönen Tag".encode(),
    "Grüße aus Köln, schönen Tag".encode("latin-1"),
    b"ok, bis gleich, 73",
] * 4

SAMPLES = [
    b"",
    b"a",
    b"73",
    b"Hallo zusammen, das Wetter ist heute schoen",
    "Grüße aus Wien \U0001f600".encode(),
    "Grüße aus Bonn".encode("latin-1"),
    bytes(range(256)),
    b"\x00\xff\x00\xfe",
    b"zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz",
    b"{CET}2026-11-01 12:00:00",
]


def codecs() -> list[T.BitCodec]:
    return [
        T.HuffTokenCodec.train("huff", TRAIN),
        T.HuffTokenCodec.train("word8", TRAIN, n_words=8),
        T.CmCodec.train("cm0", TRAIN, max_o2=0),
        T.CmCodec.train("cm64", TRAIN, max_o2=64),
    ]


def test_bit_io_roundtrip() -> None:
    rng = random.Random(1)
    vals = [(rng.getrandbits(n), n) for n in (rng.randint(1, 20) for _ in range(200))]
    bw = T.BitWriter()
    for v, n in vals:
        bw.write(v, n)
    blob = bw.finish()
    br = T.BitReader(blob)
    assert [br.read(n) for _, n in vals] == [v for v, _ in vals]


def test_trailing_zero_bytes_are_dropped_and_read_back() -> None:
    bw = T.BitWriter()
    bw.write(0b101, 3)
    bw.write(0, 40)
    assert bw.finish() == b"\xa0"
    br = T.BitReader(b"\xa0")
    assert br.read(3) == 0b101
    assert br.read(40) == 0


@pytest.mark.parametrize("data", SAMPLES)
def test_own_codecs_roundtrip(data: bytes) -> None:
    for c in codecs():
        assert c.decode(c.encode(data)) == data, c.name


def test_arithmetic_coder_random_intervals() -> None:
    rng = random.Random(7)
    seq = []
    for _ in range(500):
        total = rng.randint(2, 60000)
        lo = rng.randint(0, total - 1)
        hi = rng.randint(lo + 1, total)
        seq.append((lo, hi, total))
    bw = T.BitWriter()
    enc = T.ArithEncoder(bw)
    for lo, hi, total in seq:
        enc.encode(lo, hi, total)
    enc.finish()
    dec = T.ArithDecoder(T.BitReader(bw.finish()))
    for lo, hi, total in seq:
        t = dec.target(total)
        assert lo <= t < hi
        dec.consume(lo, hi, total)


def test_stored_fallback_bounds_expansion() -> None:
    rng = random.Random(3)
    noise = [bytes(rng.getrandbits(8) for _ in range(rng.randint(1, 120))) for _ in range(40)]
    for c in codecs():
        w = T.StoredWrapper(c)
        for data in (*noise, *SAMPLES):
            blob = w.encode(data)
            assert len(blob) <= len(data) + 1
            assert w.decode(blob) == data


def test_stored_wrapper_picks_coded_form_for_trained_text() -> None:
    c = T.CmCodec.train("cm64", TRAIN, max_o2=64)
    data = b"Hallo zusammen, das Wetter ist heute schoen"
    assert len(T.StoredWrapper(c).encode(data)) < len(data)


def test_trained_models_beat_raw_on_in_domain_text() -> None:
    data = b"Hallo zusammen, wie geht es euch heute?"
    for c in codecs():
        assert len(c.encode(data)) < len(data), c.name


def test_word_dictionary_is_used() -> None:
    c = T.HuffTokenCodec.train("word8", TRAIN, n_words=8)
    assert c.words
    assert all(len(w) >= 3 for w in c.words)
    plain = T.HuffTokenCodec.train("huff", TRAIN)
    data = b"Hallo zusammen, das Wetter ist heute"
    assert len(c.encode(data)) <= len(plain.encode(data))
    assert c.table_bytes > plain.table_bytes


def test_cm_table_size_grows_with_contexts() -> None:
    sizes = [T.CmCodec.train("cm", TRAIN, max_o2=m).table_bytes for m in (0, 16, 64)]
    assert sizes[0] < sizes[1] <= sizes[2]


def test_huffman_lengths_are_limited_and_kraft_complete() -> None:
    counts = [2**i for i in range(30)] + [1] * 20
    lengths = T.huffman_lengths(counts)
    assert max(lengths) <= T.MAX_CODE_LEN
    assert sum(2.0**-ln for ln in lengths) <= 1.0 + 1e-9


def test_bucket_and_classify() -> None:
    assert T.bucket_of(0) == "<=10"
    assert T.bucket_of(10) == "<=10"
    assert T.bucket_of(11) == "11-20"
    assert T.bucket_of(150) == "81-150"
    assert T.bucket_of(151) == ">150"
    assert T.classify(b"abc") == "ascii"
    assert T.classify("grüße".encode()) == "utf8"
    assert T.classify("grüße".encode("latin-1")) == "latin1"
    assert T.classify("ok \U0001f600".encode()) == "emoji"
    assert T.char_count("grüße".encode()) == 5
    assert T.char_count("grüße".encode("latin-1")) == 5


def test_identity_codec() -> None:
    c = T.IdentityCodec()
    assert c.decode(c.encode(b"x")) == b"x"


def test_unishox2_roundtrip_if_installed() -> None:
    pytest.importorskip("unishox2")
    c = T.Unishox2Codec()
    for data in (b"Hallo zusammen", "Grüße".encode(), "Grüße".encode("latin-1")):
        blob, out = c.roundtrip(data)
        assert out == data
        assert blob


def test_zstd_roundtrip_if_installed() -> None:
    pytest.importorskip("zstandard")
    d = T.ZstdCodec.train_dict(TRAIN * 20 + [bytes([i, i + 1, i + 2, 65, 66]) for i in range(60)], 1024)
    for minimal in (False, True):
        c = T.ZstdCodec("z", d, minimal)
        for data in SAMPLES:
            assert c.decode(c.encode(data)) == data


def test_smaz_roundtrip_if_library_given() -> None:
    lib = os.environ.get("LORABYTES_SMAZ_LIB", "")
    if not lib or not Path(lib).exists():
        pytest.skip("LORABYTES_SMAZ_LIB not set")
    c = T.SmazCodec(lib)
    for data in SAMPLES[1:]:
        assert c.decode(c.encode(data)) == data
