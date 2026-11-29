"""Short-text codecs for LORA-BYTES-01 wave 2 (experiment 05b).

Everything here works on raw payload *bytes* (the on-air bytes), so Latin-1 umlauts, UTF-8
umlauts and emoji are all just byte values to the models; nothing is decoded as text.

Own candidates (static, trained once, frozen tables, no cross-frame state):

  HuffTokenCodec  static Huffman over byte symbols plus an end symbol; with a word list it is the
                  "word-rank" variant (each dictionary word is one symbol, the rest is coded per
                  byte), the JS8 JSC idea with entropy-optimal code lengths instead of 5/9/13 bit
                  rank classes.
  CmCodec         order-2 byte context model (pruned, quantised, frozen) with escape to order 1
                  and order 0, driven by a 32 bit arithmetic coder.
  StoredWrapper   one flag bit in front of the stream: 0 = coded, 1 = stored verbatim (padded to a
                  byte), so a message never grows by more than one byte.

Baselines: Unishox2, smaz (C library through ctypes) and zstd with a trained dictionary. They are
optional third-party code and are imported lazily; the module imports without them.

Trained tables are derived from other operators' messages. They are never written under the
repository (see run_text.py).
"""

from __future__ import annotations

import bisect
import ctypes
import heapq
import re
from collections import Counter
from collections.abc import Iterable, Sequence
from typing import Protocol

EOS = 256  # end symbol of every own coder
BOS = 256  # context value before the first byte
MAX_CODE_LEN = 15  # fits a nibble in the flash table

BUCKETS: tuple[tuple[str, int, int], ...] = (
    ("<=10", 0, 10),
    ("11-20", 11, 20),
    ("21-40", 21, 40),
    ("41-80", 41, 80),
    ("81-150", 81, 150),
    (">150", 151, 10**9),
)

_WORD_RE = re.compile(rb"[A-Za-z\x80-\xff]+")


def bucket_of(n: int) -> str:
    """Length bucket label of a payload of `n` bytes."""
    for label, lo, hi in BUCKETS:
        if lo <= n <= hi:
            return label
    raise ValueError(n)


def classify(data: bytes) -> str:
    """Character class of a payload: ascii, utf8, emoji (valid UTF-8) or latin1 (invalid UTF-8)."""
    if data.isascii():
        return "ascii"
    try:
        text = data.decode("utf-8")
    except UnicodeDecodeError:
        return "latin1"
    if any(ord(c) >= 0x1F000 or 0x2600 <= ord(c) <= 0x27BF for c in text):
        return "emoji"
    return "utf8"


def char_count(data: bytes) -> int:
    """Characters in a payload: code points when valid UTF-8, bytes otherwise (Latin-1)."""
    try:
        return len(data.decode("utf-8"))
    except UnicodeDecodeError:
        return len(data)


# ---------------------------------------------------------------------------------------------
# bit I/O and arithmetic coder
# ---------------------------------------------------------------------------------------------


class BitWriter:
    """MSB-first bit sink."""

    def __init__(self) -> None:
        self._acc = 0
        self._nbits = 0
        self._out = bytearray()

    def write(self, value: int, nbits: int) -> None:
        self._acc = (self._acc << nbits) | value
        self._nbits += nbits
        while self._nbits >= 8:
            self._nbits -= 8
            self._out.append((self._acc >> self._nbits) & 0xFF)
        self._acc &= (1 << self._nbits) - 1

    def finish(self) -> bytes:
        """Pad to a byte and drop trailing zero bytes (the readers return zeros past the end)."""
        if self._nbits:
            self._out.append((self._acc << (8 - self._nbits)) & 0xFF)
            self._acc = 0
            self._nbits = 0
        return bytes(self._out).rstrip(b"\x00")


class BitReader:
    """MSB-first bit source that yields zero bits past the end."""

    def __init__(self, data: bytes, pos: int = 0) -> None:
        self._data = data
        self.pos = pos

    def bit(self) -> int:
        i = self.pos >> 3
        self.pos += 1
        if i >= len(self._data):
            return 0
        return (self._data[i] >> (7 - ((self.pos - 1) & 7))) & 1

    def read(self, nbits: int) -> int:
        v = 0
        for _ in range(nbits):
            v = (v << 1) | self.bit()
        return v


_TOP = (1 << 32) - 1
_HALF = 1 << 31
_Q1 = 1 << 30
_Q3 = _HALF + _Q1


class ArithEncoder:
    """32 bit arithmetic coder (Witten, Neal, Cleary); symbol intervals come from the caller."""

    def __init__(self, bw: BitWriter) -> None:
        self._bw = bw
        self._low = 0
        self._high = _TOP
        self._pending = 0

    def _emit(self, bit: int) -> None:
        self._bw.write(bit, 1)
        if self._pending:
            self._bw.write((1 - bit) * ((1 << self._pending) - 1), self._pending)
            self._pending = 0

    def encode(self, cum_lo: int, cum_hi: int, total: int) -> None:
        rng = self._high - self._low + 1
        self._high = self._low + rng * cum_hi // total - 1
        self._low = self._low + rng * cum_lo // total
        while True:
            if self._high < _HALF:
                self._emit(0)
            elif self._low >= _HALF:
                self._emit(1)
                self._low -= _HALF
                self._high -= _HALF
            elif self._low >= _Q1 and self._high < _Q3:
                self._pending += 1
                self._low -= _Q1
                self._high -= _Q1
            else:
                break
            self._low <<= 1
            self._high = (self._high << 1) | 1

    def finish(self) -> None:
        self._pending += 1
        self._emit(0 if self._low < _Q1 else 1)


class ArithDecoder:
    def __init__(self, br: BitReader) -> None:
        self._br = br
        self._low = 0
        self._high = _TOP
        self._value = br.read(32)
        self._rng = 0

    def target(self, total: int) -> int:
        self._rng = self._high - self._low + 1
        return ((self._value - self._low + 1) * total - 1) // self._rng

    def consume(self, cum_lo: int, cum_hi: int, total: int) -> None:
        rng = self._rng
        self._high = self._low + rng * cum_hi // total - 1
        self._low = self._low + rng * cum_lo // total
        while True:
            if self._high < _HALF:
                pass
            elif self._low >= _HALF:
                self._low -= _HALF
                self._high -= _HALF
                self._value -= _HALF
            elif self._low >= _Q1 and self._high < _Q3:
                self._low -= _Q1
                self._high -= _Q1
                self._value -= _Q1
            else:
                break
            self._low <<= 1
            self._high = (self._high << 1) | 1
            self._value = (self._value << 1) | self._br.bit()


# ---------------------------------------------------------------------------------------------
# codec interface
# ---------------------------------------------------------------------------------------------


class Codec(Protocol):
    """A message compressor: `decode(encode(x)) == x`; `table_bytes` is the flash cost of the model."""

    name: str
    table_bytes: int

    def encode(self, data: bytes) -> bytes: ...

    def decode(self, blob: bytes) -> bytes: ...


class BitCodec:
    """Base for own codecs: subclasses write/read into a shared bit stream."""

    name = ""
    table_bytes = 0

    def encode_bits(self, bw: BitWriter, data: bytes) -> None:
        raise NotImplementedError

    def decode_bits(self, br: BitReader) -> bytes:
        raise NotImplementedError

    def encode(self, data: bytes) -> bytes:
        bw = BitWriter()
        self.encode_bits(bw, data)
        return bw.finish()

    def decode(self, blob: bytes) -> bytes:
        return self.decode_bits(BitReader(blob))


class StoredWrapper:
    """Flag bit 0 = coded stream follows, 1 = stored bytes follow after padding to a byte.

    The stored form is exactly one byte longer than the input. Length of a stored message comes
    from the frame length, as it would on air.
    """

    def __init__(self, inner: BitCodec) -> None:
        self.inner = inner
        self.name = inner.name + "+stored"
        self.table_bytes = inner.table_bytes

    def encode(self, data: bytes) -> bytes:
        bw = BitWriter()
        bw.write(0, 1)
        self.inner.encode_bits(bw, data)
        coded = bw.finish()
        if len(coded) <= len(data):
            return coded
        return b"\x80" + data

    def decode(self, blob: bytes) -> bytes:
        if blob and blob[0] & 0x80:
            return blob[1:]
        br = BitReader(blob)
        br.bit()
        return self.inner.decode_bits(br)


# ---------------------------------------------------------------------------------------------
# Huffman (bytes, optionally plus a word dictionary)
# ---------------------------------------------------------------------------------------------


def huffman_lengths(counts: Sequence[int]) -> list[int]:
    """Code lengths (all symbols present, every count >= 1) limited to MAX_CODE_LEN."""
    cnt = [max(1, c) for c in counts]
    while True:
        heap: list[tuple[int, int, list[int]]] = [(c, i, [i]) for i, c in enumerate(cnt)]
        heapq.heapify(heap)
        lengths = [0] * len(cnt)
        uid = len(cnt)
        while len(heap) > 1:
            c1, _, s1 = heapq.heappop(heap)
            c2, _, s2 = heapq.heappop(heap)
            for s in s1:
                lengths[s] += 1
            for s in s2:
                lengths[s] += 1
            heapq.heappush(heap, (c1 + c2, uid, s1 + s2))
            uid += 1
        if max(lengths) <= MAX_CODE_LEN:
            return lengths
        cnt = [(c + 1) // 2 for c in cnt]


def canonical_codes(lengths: Sequence[int]) -> dict[int, tuple[int, int]]:
    """symbol -> (code, length), canonical order (length, symbol)."""
    codes: dict[int, tuple[int, int]] = {}
    code = 0
    prev = 0
    order = sorted((ln, s) for s, ln in enumerate(lengths) if ln)
    for ln, sym in order:
        code <<= ln - prev
        prev = ln
        codes[sym] = (code, ln)
        code += 1
    return codes


def tokenize(data: bytes, words: dict[bytes, int]) -> list[int]:
    """Byte values and word symbols (257 + word index); no end symbol."""
    out: list[int] = []
    pos = 0
    if words:
        for m in _WORD_RE.finditer(data):
            out.extend(data[pos : m.start()])
            w = m.group()
            i = words.get(w)
            if i is None:
                out.extend(w)
            else:
                out.append(257 + i)
            pos = m.end()
    out.extend(data[pos:])
    return out


class HuffTokenCodec(BitCodec):
    """Static Huffman over bytes, end symbol and (optionally) dictionary words."""

    def __init__(self, name: str, words: list[bytes], lengths: list[int]) -> None:
        self.name = name
        self.words = words
        self.word_index = {w: i for i, w in enumerate(words)}
        self.lengths = lengths
        self._enc = canonical_codes(lengths)
        self._dec = {(ln, code): sym for sym, (code, ln) in self._enc.items()}
        self._maxlen = max(lengths)
        nibbles = (len(lengths) + 1) // 2
        self.table_bytes = nibbles + sum(len(w) + 1 for w in words)

    @classmethod
    def train(cls, name: str, corpus: Iterable[bytes], n_words: int = 0) -> HuffTokenCodec:
        msgs = list(corpus)
        words: list[bytes] = []
        if n_words:
            wc: Counter[bytes] = Counter()
            for m in msgs:
                wc.update(_WORD_RE.findall(m))
            cand = [(c * len(w), w) for w, c in wc.items() if c >= 2 and len(w) >= 3]
            cand.sort(key=lambda t: (-t[0], t[1]))
            words = [w for _, w in cand[:n_words]]
        index = {w: i for i, w in enumerate(words)}
        counts = [1] * (257 + len(words))
        for m in msgs:
            for s in tokenize(m, index):
                counts[s] += 1
            counts[EOS] += 1
        return cls(name, words, huffman_lengths(counts))

    def encode_bits(self, bw: BitWriter, data: bytes) -> None:
        for s in tokenize(data, self.word_index):
            code, ln = self._enc[s]
            bw.write(code, ln)
        code, ln = self._enc[EOS]
        bw.write(code, ln)

    def decode_bits(self, br: BitReader) -> bytes:
        out = bytearray()
        code = 0
        ln = 0
        while True:
            code = (code << 1) | br.bit()
            ln += 1
            sym = self._dec.get((ln, code))
            if sym is None:
                if ln > self._maxlen:
                    raise ValueError("invalid Huffman code")
                continue
            code = 0
            ln = 0
            if sym == EOS:
                return bytes(out)
            if sym < 256:
                out.append(sym)
            else:
                out.extend(self.words[sym - 257])


# ---------------------------------------------------------------------------------------------
# order-2 context model with arithmetic coding
# ---------------------------------------------------------------------------------------------

# One distribution: (symbols, cumulative frequencies with len(symbols) + 1 entries, total). The
# escape symbol owns the range [cums[-1], total).
Dist = tuple[tuple[int, ...], tuple[int, ...], int]


def _quantise(counts: Counter[int], k: int) -> Dist:
    """Top-k symbols plus escape, frequencies squeezed into 8 bit (PPM-C style escape mass)."""
    total = sum(counts.values())
    top = counts.most_common(k)
    dropped = total - sum(c for _, c in top)
    esc = max(len(counts), dropped, 1)
    freqs = [c for _, c in top] + [esc]
    mx = max(freqs)
    if mx > 255:
        freqs = [max(1, f * 255 // mx) for f in freqs]
    cums = [0]
    for f in freqs:
        cums.append(cums[-1] + f)
    return tuple(s for s, _ in top), tuple(cums), cums[-1]


class CmCodec(BitCodec):
    """Pruned order-2 / order-1 / order-0 byte model, frozen, with a 32 bit arithmetic coder."""

    def __init__(self, name: str, o2: dict[int, Dist], o1: dict[int, Dist], o0: tuple[int, ...]) -> None:
        self.name = name
        self.o2 = o2
        self.o1 = o1
        self.o0 = o0  # cumulative, 258 entries
        bits = 0
        for t in o2.values():
            bits += 18 + 4 + 8 + 17 * len(t[0])  # key, count, escape freq, symbol 9 + freq 8
        for t in o1.values():
            bits += 9 + 4 + 8 + 17 * len(t[0])
        bits += 16 * 257
        self.table_bytes = (bits + 7) // 8

    @classmethod
    def train(cls, name: str, corpus: Iterable[bytes], max_o2: int, k2: int = 8, k1: int = 12) -> CmCodec:
        c2: dict[int, Counter[int]] = {}
        c1: dict[int, Counter[int]] = {}
        c0: Counter[int] = Counter()
        for m in corpus:
            a = b = BOS
            for s in (*m, EOS):
                c2.setdefault((a << 9) | b, Counter())[s] += 1
                c1.setdefault(b, Counter())[s] += 1
                c0[s] += 1
                a, b = b, s
        keep = sorted(c2.items(), key=lambda kv: (-sum(kv[1].values()), kv[0]))
        o2 = {k: _quantise(v, k2) for k, v in keep[:max_o2] if sum(v.values()) >= 2}
        o1 = {k: _quantise(v, k1) for k, v in c1.items()}
        tot = sum(c0.values()) + 257
        scale = (32768 - 257) / tot
        cum = [0]
        for s in range(257):
            cum.append(cum[-1] + max(1, int((c0[s] + 1) * scale)))
        return cls(name, o2, o1, tuple(cum))

    def encode_bits(self, bw: BitWriter, data: bytes) -> None:
        enc = ArithEncoder(bw)
        a = b = BOS
        for s in (*data, EOS):
            self._put(enc, a, b, s)
            a, b = b, s
        enc.finish()

    def _put(self, enc: ArithEncoder, a: int, b: int, s: int) -> None:
        for t in (self.o2.get((a << 9) | b), self.o1.get(b)):
            if t is None:
                continue
            syms, cums, total = t
            try:
                i = syms.index(s)
            except ValueError:
                enc.encode(cums[-2], total, total)  # escape
                continue
            enc.encode(cums[i], cums[i + 1], total)
            return
        enc.encode(self.o0[s], self.o0[s + 1], self.o0[-1])

    def decode_bits(self, br: BitReader) -> bytes:
        dec = ArithDecoder(br)
        out = bytearray()
        a = b = BOS
        while True:
            s = self._get(dec, a, b)
            if s == EOS:
                return bytes(out)
            out.append(s)
            a, b = b, s

    def _get(self, dec: ArithDecoder, a: int, b: int) -> int:
        for t in (self.o2.get((a << 9) | b), self.o1.get(b)):
            if t is None:
                continue
            syms, cums, total = t
            target = dec.target(total)
            i = bisect.bisect_right(cums, target) - 1
            dec.consume(cums[i], cums[i + 1], total)
            if i < len(syms):
                return syms[i]
        target = dec.target(self.o0[-1])
        s = bisect.bisect_right(self.o0, target) - 1
        dec.consume(self.o0[s], self.o0[s + 1], self.o0[-1])
        return s


# ---------------------------------------------------------------------------------------------
# baselines (optional third-party)
# ---------------------------------------------------------------------------------------------


class IdentityCodec:
    name = "raw"
    table_bytes = 0

    def encode(self, data: bytes) -> bytes:
        return data

    def decode(self, blob: bytes) -> bytes:
        return blob


class Unishox2Codec:
    """Unishox2 through unishox2-py3. It takes text, so invalid UTF-8 goes through Latin-1."""

    name = "unishox2"
    table_bytes = 0

    def __init__(self) -> None:
        import unishox2  # noqa: PLC0415

        self._u = unishox2
        self.transcoded = 0  # messages that needed the Latin-1 detour (needs a flag in a real frame)
        self._latin: set[bytes] = set()

    def encode(self, data: bytes) -> bytes:
        try:
            text = data.decode("utf-8")
        except UnicodeDecodeError:
            text = data.decode("latin-1")
            self.transcoded += 1
            self._latin.add(data)
        blob, _ = self._u.compress(text)
        return bytes(blob)

    def decode(self, blob: bytes, length: int | None = None) -> bytes:
        raise NotImplementedError("use roundtrip()")

    def roundtrip(self, data: bytes) -> tuple[bytes, bytes]:
        """(compressed, decoded). The original length is needed by the library (from the frame)."""
        blob = self.encode(data)
        was_latin = data in self._latin
        n_text = len(data.decode("latin-1").encode("utf-8")) if was_latin else len(data)
        text = self._u.decompress(blob, n_text)
        out = text.encode("latin-1") if was_latin else text.encode("utf-8")
        return blob, out


class SmazCodec:
    """antirez smaz through a shared library built from the C reference (path given by the caller)."""

    name = "smaz"
    table_bytes = 0

    def __init__(self, lib_path: str) -> None:
        self._lib = ctypes.CDLL(lib_path)
        for fn in (self._lib.smaz_compress, self._lib.smaz_decompress):
            fn.argtypes = [ctypes.c_char_p, ctypes.c_int, ctypes.c_char_p, ctypes.c_int]
            fn.restype = ctypes.c_int

    def encode(self, data: bytes) -> bytes:
        size = 2 * len(data) + 16
        buf = ctypes.create_string_buffer(size)
        n = self._lib.smaz_compress(data, len(data), buf, size)
        if n > size:
            raise RuntimeError("smaz output buffer too small")
        return buf.raw[:n]

    def decode(self, blob: bytes) -> bytes:
        size = 8 * len(blob) + 16
        buf = ctypes.create_string_buffer(size)
        n = self._lib.smaz_decompress(blob, len(blob), buf, size)
        if n > size:
            raise RuntimeError("smaz output buffer too small")
        return buf.raw[:n]


class ZstdCodec:
    """zstd with a trained dictionary. `minimal` drops magic, dict id, content size and checksum."""

    def __init__(self, name: str, dict_data: bytes, minimal: bool) -> None:
        import zstandard as zstd  # noqa: PLC0415

        self.name = name
        self.table_bytes = len(dict_data)
        d = zstd.ZstdCompressionDict(dict_data)
        if minimal:
            params = zstd.ZstdCompressionParameters.from_level(
                19, format=zstd.FORMAT_ZSTD1_MAGICLESS, write_dict_id=0, write_content_size=0, write_checksum=0
            )
            self._c = zstd.ZstdCompressor(dict_data=d, compression_params=params)
            self._d = zstd.ZstdDecompressor(dict_data=d, format=zstd.FORMAT_ZSTD1_MAGICLESS)
        else:
            self._c = zstd.ZstdCompressor(level=19, dict_data=d, write_checksum=False, write_content_size=False)
            self._d = zstd.ZstdDecompressor(dict_data=d)

    @staticmethod
    def train_dict(samples: Sequence[bytes], size: int) -> bytes:
        import zstandard as zstd  # noqa: PLC0415

        return zstd.train_dictionary(size, list(samples), level=19).as_bytes()

    def encode(self, data: bytes) -> bytes:
        return self._c.compress(data)

    def decode(self, blob: bytes) -> bytes:
        return self._d.decompress(blob, max_output_size=4096)
