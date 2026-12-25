"""MC5 structure encoder: binary envelope, callsign packing, path compression, POS/HEY/ACK fields.

Campaign LORA-BYTES-01, wave 2 (document 05a). Everything here works on the parsed `Frame`
of `lora_corpus.parse`; text payloads of chat and control frames stay raw UTF-8 (the text
experiment is measured elsewhere).

Variants are cumulative `Config` values (see `VARIANTS`):

  V1   binary envelope (1 byte version/type, 12 bit message id, packed flags, ASCII callsigns,
       no FCS, no trailer; device info HW/FW moved to HEY)
  V2   V1 + base-37 callsigns with SSID
  V3a  V2 + path as originator + relay count        (3b: 1 byte hashes, 3c: 2 byte hashes)
  V4   V3c + POS as typed binary fields
  V5   V4 + HEY signal reports, text ack and gateway ack as fixed-shape binary

Bit layout (MSB first, no alignment except one pad at the end of the frame; a text payload is the
rest of the frame, its length is implied by the PHY length):

  type byte   version(3) = 1 | type(5)
  msg id      wide(1); wide ? id(32) : counter(10) + retry(2)
  flags       server(1) track(1) mesh(1) app_offline(1) ; hop(3)   [keep_mod: mod(4) country(4) lasthw(8)]
  path        relays(4) ; call[0] ; then per mode: calls / nothing / 8 bit / 16 bit hashes
  dest        TEXT: code(2) '*' | group(17) | call | string ; POS/HEY: 1 bit

Gateway ack: type byte | hop(3) | originator call hash(16) | acked counter+retry(12), 5 bytes; the
wide form (counter over 999) carries the full 32 bit acked id instead of hash and counter.

The decoder returns a `Dec`; `Codec.expected()` projects the original frame onto what the
variant keeps, so `decode(encode(f)) == expected(f)` is the round-trip test.
"""

from __future__ import annotations

import math
import re
from collections import Counter
from dataclasses import dataclass
from typing import Any

from ..parse import (
    CALL_RE,
    KIND_ACK,
    KIND_AT_OTHER,
    KIND_CTRL,
    KIND_HEY,
    KIND_POS,
    KIND_TXT,
    KIND_TXT_ACK,
    Frame,
    classify_text,
    dest_kind,
)
from ..stats import POS_HEAD_RE, TAIL_START_RE, TAIL_TOKEN_RE

VERSION = 1
T_TEXT, T_POS, T_HEY, T_ATOTHER, T_TXTACK, T_ACK, T_ACKW = range(7)

COUNTER_MAX = 999  # kMsgIdMax, src/msgid_counter.h:49
ID_BITS = 12  # counter (10 bit) + retry bits (bits 10-11 of the MC4 id)
GROUP_BITS = 17
SSID_NONE = 127
B37_CHARS = 6
POS_GRID_BITS = (21, 22)  # 0.01 arc minute grid, lossless for MC4 positions
POS_Q22_BITS = (22, 23)
POS_Q24_BITS = (24, 25)
GRID_UNITS_PER_DEG = 6000  # 0.01 arc minute
TAIL_ORDER = "BANPHTOFQGCRVUIDY"  # PositionToAPRS emission order, doc 11 section 1.8.3
HEY_DEVINFO_BITS = 24  # HW 8, FW 8, FW sub 8

_B37 = "\0" + "0123456789" + "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
_B37_IDX = {c: i for i, c in enumerate(_B37)}
_B37_RE = re.compile(r"([A-Z0-9]{1,6})(?:-(\d{1,3}))?")
_HEY_RE = re.compile(r"R(?:(\d+);)?((?:\d+,)?\d+,-?\d+;)*")
_HEY_ITEM_RE = re.compile(r"(?:(\d+),)?(\d+),(-?\d+);")


class Mc5Error(ValueError):
    """The frame cannot be encoded or the bytes cannot be decoded."""


class Unrepresentable(Mc5Error):
    """The frame does not fit the MC5 layout (counted as passthrough, not as a failure)."""


@dataclass(frozen=True)
class Config:
    """One cumulative encoder variant."""

    name: str
    call_pack: bool = False
    path_mode: str = "full"  # full | count | h8 | h16
    pos_mode: str = "text"  # text | grid | q22 | q24
    hey_ack_bin: bool = False  # HEY reports, text ack, DM ack request, gateway ack as binary
    hey_devinfo: bool = True  # HW/FW/FW sub carried in HEY (moved out of the trailer)
    text_codec: bool = False  # chat, control and POS comment text through the trained text codec
    keep_mod: bool = False  # MOD byte (modulation, country) and LASTHW kept in every frame (2 B)


V1 = Config("V1")
V2 = Config("V2", call_pack=True)
V3A = Config("V3a", call_pack=True, path_mode="count")
V3B = Config("V3b", call_pack=True, path_mode="h8")
V3C = Config("V3c", call_pack=True, path_mode="h16")
V4 = Config("V4", call_pack=True, path_mode="h16", pos_mode="q22")
V5 = Config("V5", call_pack=True, path_mode="h16", pos_mode="q22", hey_ack_bin=True)
VARIANTS: tuple[Config, ...] = (V1, V2, V3A, V3B, V3C, V4, V5)
# V6 needs trained models (encoders/text.py, kept outside the repository), so it is not in VARIANTS.
V6 = Config("V6", True, "h16", "q22", True, True, True)
TEXT_DOMAINS = ("chat_core", "ctrl", "pos_comment")


@dataclass
class Dec:
    """What a decoder recovers (and what `Codec.expected` says it should recover)."""

    kind: str
    ftype: str
    wide: bool
    msg_id: int  # low 12 bits, or the full 32 bit id when `wide`
    flags: tuple[int, int, int]
    hop: int
    path: tuple[str, ...]
    dest: str
    payload: str
    devinfo: tuple[int, int, str] | None = None
    acked: int = -1
    ack_hop: int = -1
    acked_orig: int = -1  # gateway ack: 16 bit hash of the originator call (-1: wide form, full id)
    offline: int = 0  # flag byte bit 5 `msg_app_offline` (the corpus cannot see it, always 0 there)
    modinfo: tuple[int, int, int] | None = None  # (mod, country, lasthw) when `keep_mod`


class BitWriter:
    """Append-only MSB-first bit buffer."""

    __slots__ = ("n", "v")

    def __init__(self) -> None:
        self.v = 0
        self.n = 0

    def put(self, val: int, bits: int) -> None:
        if val < 0 or val >> bits:
            raise Unrepresentable(f"value {val} does not fit {bits} bits")
        self.v = (self.v << bits) | val
        self.n += bits

    def put_bytes(self, data: bytes) -> None:
        self.v = (self.v << (8 * len(data))) | int.from_bytes(data, "big")
        self.n += 8 * len(data)

    def to_bytes(self) -> bytes:
        pad = -self.n % 8
        return (self.v << pad).to_bytes((self.n + pad) // 8, "big")


class BitReader:
    """MSB-first bit reader over a byte string."""

    __slots__ = ("pos", "total", "v")

    def __init__(self, data: bytes) -> None:
        self.v = int.from_bytes(data, "big")
        self.total = 8 * len(data)
        self.pos = 0

    def get(self, bits: int) -> int:
        shift = self.total - self.pos - bits
        if shift < 0:
            raise Mc5Error("frame too short")
        self.pos += bits
        return (self.v >> shift) & ((1 << bits) - 1)

    def get_bytes(self, n: int) -> bytes:
        return self.get(8 * n).to_bytes(n, "big") if n else b""

    def remaining(self) -> int:
        return self.total - self.pos


def pb(s: str) -> bytes:
    return s.encode("utf-8", "surrogateescape")


def ps(b: bytes) -> str:
    return b.decode("utf-8", "surrogateescape")


# ---------------------------------------------------------------- callsigns


def b37_pack(call: str) -> tuple[int, int] | None:
    """(32 bit base-37 value of the base call, SSID code 0..127) or None when it does not fit."""
    m = _B37_RE.fullmatch(call)
    if m is None:
        return None
    ssid = m[2]
    if ssid is None:
        code = SSID_NONE
    else:
        if str(int(ssid)) != ssid or int(ssid) >= SSID_NONE:
            return None
        code = int(ssid)
    base = m[1].ljust(B37_CHARS, "\0")
    val = 0
    for ch in base:
        val = val * 37 + _B37_IDX[ch]
    return val, code


def b37_unpack(val: int, code: int) -> str:
    chars = []
    for _ in range(B37_CHARS):
        val, r = divmod(val, 37)
        chars.append(_B37[r])
    base = "".join(reversed(chars)).rstrip("\0")
    return base if code == SSID_NONE else f"{base}-{code}"


def call_escape_reason(call: str) -> str | None:
    """Why `call` needs the ASCII escape of the packed scheme; None when it packs."""
    if b37_pack(call) is not None:
        return None
    m = re.fullmatch(r"([A-Za-z0-9]+)(?:-(\d+))?", call)
    if m is None:
        return "charset"
    if m[1] != m[1].upper():
        return "lowercase"
    if len(m[1]) > B37_CHARS:
        return "base_too_long"
    return "ssid_form"


def fnv1a32(text: str) -> int:
    h = 0x811C9DC5
    for b in text.encode("ascii", "replace"):
        h = ((h ^ b) * 0x01000193) & 0xFFFFFFFF
    return h


def call_hash(call: str, bits: int) -> int:
    """1 or 2 byte path hash of a callsign (FNV-1a, xor-folded)."""
    h = fnv1a32(call)
    h16 = (h >> 16) ^ (h & 0xFFFF)
    return h16 if bits == 16 else (h16 >> 8) ^ (h16 & 0xFF)


# ---------------------------------------------------------------- position and tail fields

# key -> (kind, bits, offset). 'dec1'/'dec2' are fixed point with 1/2 decimals.
_FIELDS: dict[str, tuple[str, int, int]] = {
    "B": ("z3", 7, 0),
    "A": ("z6", 16, 0),
    "N": ("int", 7, 0),
    "P": ("dec1", 14, 0),
    "H": ("dec1", 10, 0),
    "T": ("dec1", 12, 400),
    "O": ("dec1", 12, 400),
    "F": ("int", 14, 500),
    "Q": ("dec1", 14, 0),
    "G": ("dec1", 16, 0),
    "C": ("int", 16, 0),
    "U": ("dec2", 14, 0),
    "I": ("dec1", 12, 2048),
}
_V_CODES = {"2": 1, "3": 2, "5": 3}
_V_TEXT = {1: "2", 2: "3", 3: "5"}


def _field_parse(kind: str, text: str) -> int | None:
    if kind in ("z3", "z6", "int"):
        if re.fullmatch(r"-?\d+", text) is None:
            return None
        return int(text)
    m = re.fullmatch(r"(-?)(\d+)\.(\d+)", text)
    if m is None or len(m[3]) != (1 if kind == "dec1" else 2):
        return None
    v = int(m[2]) * 10 ** len(m[3]) + int(m[3])
    return -v if m[1] else v


def _field_render(kind: str, v: int) -> str:
    if kind == "z3":
        return f"{v:03d}"
    if kind == "z6":
        return f"{v:06d}"
    if kind == "int":
        return str(v)
    scale = 10 if kind == "dec1" else 100
    sign = "-" if v < 0 else ""
    a = abs(v)
    return f"{sign}{a // scale}.{a % scale:0{1 if kind == 'dec1' else 2}d}"


def derived_v(keys: set[str]) -> str | None:
    """Sensor-block version the encoder emits next to /G=, /C= or /U= /I= (doc 11 section 1.8.2)."""
    if "G" in keys:
        return "3"
    if "C" in keys:
        return "2"
    if "U" in keys or "I" in keys:
        return "5"
    return None


def pos_units(lat_s: str, ns: str, lon_s: str, ew: str) -> tuple[int, int]:
    """Signed positions in 0.01 arc minute units from the ddmm.mm / dddmm.mm strings."""
    lat = int(lat_s[:2]) * 6000 + int(lat_s[2:4]) * 100 + int(lat_s[5:7])
    lon = int(lon_s[:3]) * 6000 + int(lon_s[3:5]) * 100 + int(lon_s[6:8])
    return (-lat if ns == "S" else lat), (-lon if ew == "W" else lon)


def render_units(u: int, lon: bool) -> str:
    a = abs(u)
    deg, rest = divmod(a, GRID_UNITS_PER_DEG)
    if lon:
        return f"{deg:03d}{rest // 100:02d}.{rest % 100:02d}{'W' if u < 0 else 'E'}"
    return f"{deg:02d}{rest // 100:02d}.{rest % 100:02d}{'S' if u < 0 else 'N'}"


def quantize(deg: float, span: float, bits: int) -> int:
    """Nearest cell of a `bits` wide uniform grid over [-span/2, +span/2]."""
    q = round((deg + span / 2) / span * (1 << bits))
    return max(0, min((1 << bits) - 1, q))


def dequantize(q: int, span: float, bits: int) -> float:
    return q * span / (1 << bits) - span / 2


def quant_step_m(bits: int, span: float) -> float:
    """Cell size in metres along a meridian (or the equator for longitude)."""
    return span / (1 << bits) * 111_320.0


@dataclass
class PosParts:
    lat_u: int
    lon_u: int
    tbl: str
    sym: str
    atxt: str
    name: str | None  # None: no '#' in the comment; otherwise the text after the last '#'
    fields: dict[str, int]
    vcode: int  # 0 implicit, 1..3 explicit (2/3/5), -1 no /V=
    groups: tuple[int, ...]
    d_bits: str
    y: bool
    # Tag keys in the order the sender wrote them; "" means TAIL_ORDER (the firmware default).
    order: str = ""


def _canon(keys: set[str]) -> list[str]:
    return [k for k in TAIL_ORDER if k in keys]


def order_perm_bits(n: int) -> int:
    """Bits of the order code for n tags: ceil(log2(n!))."""
    return (math.factorial(n) - 1).bit_length()


def order_encode(order: str, canon: list[str]) -> int:
    """Permutation index (Lehmer code, mixed radix) of `order` against the canonical list."""
    pool = list(canon)
    code = 0
    for i, k in enumerate(order):
        j = pool.index(k)
        pool.pop(j)
        code = code * (len(canon) - i) + j
    return code


def order_decode(code: int, canon: list[str]) -> str:
    n = len(canon)
    digits: list[int] = []
    for i in range(n):
        radix = i + 1
        digits.append(code % radix)
        code //= radix
    pool = list(canon)
    return "".join(pool.pop(j) for j in reversed(digits))


def pos_render(p: PosParts) -> str:
    out = [render_units(p.lat_u, False), p.tbl, render_units(p.lon_u, True), p.sym, p.atxt]
    if p.name is not None:
        out.append("#" + p.name)
    keys = set(p.fields) | ({"R"} if p.groups else set()) | ({"D"} if p.d_bits else set())
    keys |= {"Y"} if p.y else set()
    emit = TAIL_ORDER
    present = keys | ({"V"} if p.vcode >= 0 else set())
    if p.order and sorted(p.order) == sorted(present):
        emit = p.order
    for k in emit:
        if k in p.fields:
            kind = _FIELDS[k][0]
            txt = _field_render(kind, p.fields[k])
            out.append(f"/N{txt}" if k == "N" else f"/{k}={txt}")
        elif k == "R" and p.groups:
            out.append("/R=" + "".join(f"{g};" for g in p.groups))
        elif k == "V" and p.vcode >= 0:
            v = derived_v(keys) if p.vcode == 0 else _V_TEXT[p.vcode]
            out.append(f"/V={v}")
        elif k == "D" and p.d_bits:
            out.append("/D=" + p.d_bits)
        elif k == "Y" and p.y:
            out.append("/Y=1")
    return "".join(out)


def pos_parse(payload: str) -> PosParts | None:
    """Split a POS payload into typed parts; None when any part is outside the typed layout.

    The tag order is recorded in `PosParts.order` (empty when it is TAIL_ORDER), so a reordered
    frame renders back to the same text. The caller still compares `pos_render` with the original
    text, so any odd format (leading zeros, unknown keys) falls back to raw text instead of changing the message.
    """
    m = POS_HEAD_RE.match(payload)
    if m is None:
        return None
    lat_u, lon_u = pos_units(m[1][:7], m[1][7], m[3][:8], m[3][8])
    if abs(lat_u) > 90 * GRID_UNITS_PER_DEG or abs(lon_u) > 180 * GRID_UNITS_PER_DEG:
        return None
    rest = payload[m.end() :]
    t = TAIL_START_RE.search(rest)
    comment, tail = (rest, "") if t is None else (rest[: t.start()], rest[t.start() :])
    h = comment.rfind("#")
    atxt, name = (comment[:h], comment[h + 1 :]) if h >= 0 else (comment, None)
    fields: dict[str, int] = {}
    groups: tuple[int, ...] = ()
    d_bits = ""
    y = False
    vtext: str | None = None
    seen: list[str] = []
    for tm in TAIL_TOKEN_RE.finditer(tail):
        key = tm[1] if tm[1] else "N"
        val = tm[2] if tm[1] else tm[3]
        seen.append(key)
        if key in _FIELDS:
            v = _field_parse(_FIELDS[key][0], val)
            if v is None:
                return None
            fields[key] = v
        elif key == "R":
            if re.fullmatch(r"(?:\d+;){1,6}", val) is None:
                return None
            groups = tuple(int(g) for g in val.split(";") if g)
        elif key == "D":
            if re.fullmatch(r"[01]{8}", val) is None:
                return None
            d_bits = val
        elif key == "Y":
            if val != "1":
                return None
            y = True
        elif key == "V":
            vtext = val
        else:
            return None
    if len(set(seen)) != len(seen):
        return None
    vcode = -1
    if vtext is not None:
        keys = set(fields) | ({"R"} if groups else set()) | ({"D"} if d_bits else set())
        if y:
            keys.add("Y")
        if vtext == derived_v(keys):
            vcode = 0
        elif vtext in _V_CODES:
            vcode = _V_CODES[vtext]
        else:
            return None
    order = "".join(seen)
    if order == "".join(_canon(set(seen))):
        order = ""
    return PosParts(lat_u, lon_u, m[2], m[4], atxt, name, fields, vcode, groups, d_bits, y, order)


# ---------------------------------------------------------------- the codec


class Codec:
    """Encoder, decoder and projection for one `Config`."""

    def __init__(
        self,
        cfg: Config,
        models: dict[str, Any] | None = None,
        node_calls: dict[int, str] | None = None,
    ) -> None:
        """`models` maps TEXT_DOMAINS to `text.StoredWrapper`-style codecs (V6 only).

        `node_calls` maps the 20 bit node part of a message id to the originator call. It stands in
        for what a real node knows (the call of the message it acks); the corpus ack only carries
        the acked id, so the driver builds the table from the data frames of the same run.
        """
        self.cfg = cfg
        self.models = models or {}
        self.node_calls: dict[int, str] = {} if node_calls is None else node_calls
        if cfg.text_codec and not all(d in self.models for d in TEXT_DOMAINS):
            raise ValueError("text_codec needs a model for each of " + ", ".join(TEXT_DOMAINS))
        if cfg.pos_mode == "grid":
            self.pos_bits = POS_GRID_BITS
        elif cfg.pos_mode == "q22":
            self.pos_bits = POS_Q22_BITS
        elif cfg.pos_mode == "q24":
            self.pos_bits = POS_Q24_BITS
        else:
            self.pos_bits = (0, 0)

    # ------------------------------------------------------------ text codec

    def _tx_enc(self, domain: str, data: bytes) -> bytes:
        """Compressed text blob; stored form (0x80 + data) when coding gives nothing usable."""
        if not self.cfg.text_codec or not data:
            return data
        blob: bytes = self.models[domain].encode(data)
        return blob or b"\x80" + data

    def _tx_dec(self, domain: str, blob: bytes) -> bytes:
        if not self.cfg.text_codec or not blob:
            return blob
        out: bytes = self.models[domain].decode(blob)
        return out

    # ------------------------------------------------------------ small coders

    def _put_ascii(self, w: BitWriter, s: str) -> None:
        if not s.isascii() or len(s) > 31:
            raise Unrepresentable("string")
        w.put(len(s), 5)
        w.put_bytes(s.encode("ascii"))

    def _get_ascii(self, r: BitReader) -> str:
        n = r.get(5)
        return r.get_bytes(n).decode("ascii")

    def _put_call(self, w: BitWriter, call: str, tally: Counter[str]) -> None:
        if not self.cfg.call_pack:
            self._put_ascii(w, call)
            return
        tally["calls"] += 1
        packed = b37_pack(call)
        if packed is None:
            tally["call_escape"] += 1
            tally["call_escape:" + str(call_escape_reason(call))] += 1
            w.put(1, 1)
            self._put_ascii(w, call)
            return
        w.put(0, 1)
        w.put(packed[0], 32)
        w.put(packed[1], 7)

    def _get_call(self, r: BitReader) -> str:
        if self.cfg.call_pack:
            if r.get(1):
                return self._get_ascii(r)
            val = r.get(32)
            return b37_unpack(val, r.get(7))
        return self._get_ascii(r)

    def _put_id(self, w: BitWriter, msg_id: int) -> bool:
        wide = (msg_id & 0x3FF) > COUNTER_MAX
        w.put(int(wide), 1)
        if wide:
            w.put(msg_id, 32)
        else:
            w.put(msg_id & ((1 << ID_BITS) - 1), ID_BITS)
        return wide

    def _hash_bits(self) -> int:
        return {"h8": 8, "h16": 16}.get(self.cfg.path_mode, 0)

    def _put_path(self, w: BitWriter, path: tuple[str, ...], tally: Counter[str]) -> None:
        relays = len(path) - 1
        w.put(relays, 4)
        self._put_call(w, path[0], tally)
        mode = self.cfg.path_mode
        if mode == "full":
            for c in path[1:]:
                self._put_call(w, c, tally)
        elif mode in ("h8", "h16"):
            hb = self._hash_bits()
            for c in path[1:]:
                w.put(call_hash(c, hb), hb)

    def _get_path(self, r: BitReader) -> tuple[str, ...]:
        relays = r.get(4)
        origin = self._get_call(r)
        mode = self.cfg.path_mode
        if mode == "full":
            return (origin, *[self._get_call(r) for _ in range(relays)])
        if mode == "count":
            return (origin, f"+{relays}")
        hb = self._hash_bits()
        return (origin, *[f"#{r.get(hb):0{hb // 4}X}" for _ in range(relays)])

    def _view_path(self, path: tuple[str, ...]) -> tuple[str, ...]:
        mode = self.cfg.path_mode
        if mode == "full":
            return path
        if mode == "count":
            return (path[0], f"+{len(path) - 1}")
        hb = self._hash_bits()
        return (path[0], *[f"#{call_hash(c, hb):0{hb // 4}X}" for c in path[1:]])

    def _put_dest_text(self, w: BitWriter, dest: str, tally: Counter[str]) -> int:
        if dest == "*":
            w.put(0, 2)
            return 0
        if dest.isdigit() and str(int(dest)) == dest and int(dest) < (1 << GROUP_BITS):
            w.put(1, 2)
            w.put(int(dest), GROUP_BITS)
            return 1
        if dest_kind(dest) == "dm" and CALL_RE.match(dest):
            w.put(2, 2)
            self._put_call(w, dest, tally)
            return 2
        w.put(3, 2)
        self._put_ascii(w, dest)
        return 3

    def _get_dest_text(self, r: BitReader) -> tuple[str, int]:
        code = r.get(2)
        if code == 0:
            return "*", 0
        if code == 1:
            return str(r.get(GROUP_BITS)), 1
        if code == 2:
            return self._get_call(r), 2
        return self._get_ascii(r), 3

    # ------------------------------------------------------------ header

    def _put_header(
        self, w: BitWriter, typ: int, f: Frame, tally: Counter[str]
    ) -> bool:
        if f.flag_m not in (0, 1) or f.flag_s not in (0, 1) or f.flag_t not in (0, 1):
            raise Unrepresentable("flags")
        if f.hop > 7 or not 1 <= len(f.path) <= 16:
            raise Unrepresentable("hop or path")
        w.put((VERSION << 5) | typ, 8)
        wide = self._put_id(w, f.msg_id)
        w.put(f.flag_s, 1)
        w.put(f.flag_t, 1)
        w.put(f.flag_m, 1)
        w.put(_offline(f), 1)
        w.put(f.hop, 3)
        if self.cfg.keep_mod:
            if not (0 <= f.mod < 16 and 0 <= f.country < 16 and 0 <= f.lasthw < 256):
                raise Unrepresentable("modinfo")
            w.put(f.mod, 4)
            w.put(f.country, 4)
            w.put(f.lasthw, 8)
        self._put_path(w, f.path, tally)
        return wide

    # ------------------------------------------------------------ encode

    def encode(self, f: Frame, tally: Counter[str]) -> tuple[bytes | None, int]:
        """(MC5 bytes, payload bytes left as text). Bytes None: the frame goes unchanged.

        Raises Unrepresentable for a frame the layout cannot hold (counted as passthrough).
        """
        k = f.kind
        if k == KIND_ACK:
            return self._enc_ack(f)
        if k in (KIND_TXT, KIND_CTRL, KIND_TXT_ACK):
            return self._enc_text(f, tally)
        if k == KIND_POS:
            return self._enc_pos(f, tally)
        if k == KIND_HEY:
            return self._enc_hey(f, tally)
        if k == KIND_AT_OTHER:
            w = BitWriter()
            self._put_header(w, T_ATOTHER, f, tally)
            self._put_ascii(w, f.dest)
            body = pb(f.payload)
            w.put_bytes(body)
            return w.to_bytes(), len(body)
        raise Unrepresentable("kind")

    def ack_orig_hash(self, acked_id: int) -> int:
        """16 bit hash of the originator call of an acked id (node part of the id via `node_calls`).

        A node unknown to the table gets a stand-in call built from the node part; that only
        matters for the measurement, a real gateway hashes the call of the message it acks.
        """
        node = acked_id >> ID_BITS
        return call_hash(self.node_calls.get(node) or f"#{node:05X}", 16)

    def _enc_ack(self, f: Frame) -> tuple[bytes | None, int]:
        if not self.cfg.hey_ack_bin:
            return None, 0
        if f.acked_id < 0 or f.hop > 7:
            raise Unrepresentable("legacy ack")
        w = BitWriter()
        wide = (f.acked_id & 0x3FF) > COUNTER_MAX
        w.put((VERSION << 5) | (T_ACKW if wide else T_ACK), 8)
        w.put(f.hop, 3)
        if wide:
            w.put(f.acked_id, 32)
        else:
            w.put(self.ack_orig_hash(f.acked_id), 16)
            w.put(f.acked_id & ((1 << ID_BITS) - 1), ID_BITS)
        return w.to_bytes(), 0

    def _enc_text(self, f: Frame, tally: Counter[str]) -> tuple[bytes, int]:
        cfg = self.cfg
        payload = f.payload
        if cfg.hey_ack_bin and f.kind == KIND_TXT_ACK and dest_kind(f.dest) == "dm":
            m = re.fullmatch(r"(.{9}):(ack|rej)(\d{3})", payload)
            if m and m[1] == f"{f.dest:<9.9}":
                w = BitWriter()
                self._put_header(w, T_TXTACK, f, tally)
                self._put_dest_text(w, f.dest, tally)
                w.put(int(m[2] == "rej"), 1)
                w.put(int(m[3]), 10)
                return w.to_bytes(), 0
            tally["textack_raw"] += 1
        w = BitWriter()
        wide = self._put_header(w, T_TEXT, f, tally)
        code = self._put_dest_text(w, f.dest, tally)
        if cfg.hey_ack_bin and code == 2:
            m = re.search(r"\{(\d{3})$", payload)
            strip = bool(m) and not wide and int(m[1]) == (f.msg_id & 0x3FF)
            w.put(int(strip), 1)
            tally["dm_text"] += 1
            if strip:
                tally["ackreq_stripped"] += 1
                payload = payload[:-4]
        body = pb(payload)
        if cfg.text_codec:
            ctrl = f.kind == KIND_CTRL
            w.put(int(ctrl), 1)
            body = self._tx_enc("ctrl" if ctrl else "chat_core", body)
        w.put_bytes(body)
        return w.to_bytes(), len(body)

    def _enc_pos(self, f: Frame, tally: Counter[str]) -> tuple[bytes, int]:
        cfg = self.cfg
        w = BitWriter()
        self._put_header(w, T_POS, f, tally)
        if f.dest == "*":
            w.put(0, 1)
        else:
            w.put(1, 1)
            self._put_ascii(w, f.dest)
        if cfg.pos_mode == "text":
            body = pb(f.payload)
            w.put_bytes(body)
            return w.to_bytes(), len(body)
        parts = pos_parse(f.payload)
        bits = None
        if parts is not None and pos_render(parts) == f.payload:
            bits = self._pos_bits(parts)
        if bits is None:
            tally["pos_raw"] += 1
            w.put(0, 1)
            body = pb(f.payload)
            w.put_bytes(body)
            return w.to_bytes(), len(body)
        assert parts is not None
        w.put(1, 1)
        for val, n in bits:
            w.put(val, n)
        blob = self._tx_enc("pos_comment", pb(parts.atxt))
        text = len(blob) + (len(pb(parts.name)) if parts.name is not None else 0)
        w.put_bytes(blob)
        if parts.name is not None:
            w.put_bytes(pb(parts.name))
        return w.to_bytes(), text

    def _pos_bits(self, p: PosParts) -> list[tuple[int, int]] | None:
        """Bit fields of a binary POS body up to (excluding) the comment bytes; None: no fit."""
        out: list[tuple[int, int]] = []
        bl, bo = self.pos_bits
        if self.cfg.pos_mode == "grid":
            out.append((p.lat_u + 90 * GRID_UNITS_PER_DEG, bl))
            out.append((p.lon_u + 180 * GRID_UNITS_PER_DEG, bo))
        else:
            out.append((quantize(p.lat_u / GRID_UNITS_PER_DEG, 180.0, bl), bl))
            out.append((quantize(p.lon_u / GRID_UNITS_PER_DEG, 360.0, bo), bo))
        if p.tbl == "/" and p.sym == "#":
            out.append((0, 1))
        else:
            if ord(p.tbl) > 127 or ord(p.sym) > 127:
                return None
            out += [(1, 1), (ord(p.tbl), 8), (ord(p.sym), 8)]
        a, nm = self._tx_enc("pos_comment", pb(p.atxt)), (pb(p.name) if p.name is not None else b"")
        if len(a) > 31 or len(nm) > 30:
            return None
        out.append((len(a), 5))
        out.append((0 if p.name is None else len(nm) + 1, 5))
        # The comment bytes follow; the lengths are fixed by now.
        present = 0
        for k in TAIL_ORDER:
            present = (present << 1) | int(self._has(p, k))
        out.append((present, len(TAIL_ORDER)))
        # Tag order: one flag bit, only when two or more tags are present (a single tag has no
        # order); when set, a permutation index of ceil(log2(n!)) bits follows. The default
        # order (TAIL_ORDER) costs that one flag bit and nothing else.
        canon = _canon({k for k in TAIL_ORDER if self._has(p, k)})
        if len(canon) >= 2:
            out.append((int(bool(p.order)), 1))
            if p.order:
                out.append((order_encode(p.order, canon), order_perm_bits(len(canon))))
        for k in TAIL_ORDER:
            if k in _FIELDS and k in p.fields:
                kind, nbits, off = _FIELDS[k]
                out.append((p.fields[k] + off, nbits))
            elif k == "R" and p.groups:
                if any(g >= 1 << GROUP_BITS for g in p.groups):
                    return None
                out.append((len(p.groups) - 1, 3))
                out += [(g, GROUP_BITS) for g in p.groups]
            elif k == "V" and p.vcode >= 0:
                out.append((p.vcode, 2))
            elif k == "D" and p.d_bits:
                out.append((int(p.d_bits, 2), 8))
        for k, v in p.fields.items():
            nbits, off = _FIELDS[k][1], _FIELDS[k][2]
            if not 0 <= v + off < 1 << nbits:
                return None
        return out

    @staticmethod
    def _has(p: PosParts, k: str) -> bool:
        if k in _FIELDS:
            return k in p.fields
        return {
            "R": bool(p.groups),
            "V": p.vcode >= 0,
            "D": bool(p.d_bits),
            "Y": p.y,
        }[k]

    def _enc_hey(self, f: Frame, tally: Counter[str]) -> tuple[bytes, int]:
        cfg = self.cfg
        if f.dest not in ("H", "HG"):
            raise Unrepresentable("hey dest")
        w = BitWriter()
        self._put_header(w, T_HEY, f, tally)
        w.put(int(f.dest == "HG"), 1)
        if cfg.hey_devinfo:
            if f.hw < 0 or f.fw < 0 or len(f.fw_sub) != 1 or not f.fw_sub.isascii():
                raise Unrepresentable("devinfo")
            w.put(f.hw, 8)
            w.put(f.fw, 8)
            w.put(ord(f.fw_sub), 8)
        if cfg.hey_ack_bin:
            items = self._hey_items(f.payload)
            if items is None:
                tally["hey_raw"] += 1
                w.put(0, 1)
            else:
                n, rep = items
                w.put(1, 1)
                w.put(int(n is not None), 1)
                w.put(n or 0, 7)
                w.put(len(rep), 4)
                for cnt, rssi, snr in rep:
                    w.put(int(cnt is not None), 1)
                    if cnt is not None:
                        w.put(cnt, 7)
                    w.put(rssi, 8)
                    w.put(snr + 32, 6)
                return w.to_bytes(), 0
        body = pb(f.payload)
        w.put_bytes(body)
        return w.to_bytes(), len(body)

    @staticmethod
    def _hey_items(
        payload: str,
    ) -> tuple[int | None, list[tuple[int | None, int, int]]] | None:
        if _HEY_RE.fullmatch(payload) is None:
            return None
        m = re.match(r"R(?:(\d+);)?", payload)
        assert m is not None
        n = int(m[1]) if m[1] is not None else None
        rep = []
        for it in _HEY_ITEM_RE.finditer(payload, m.end()):
            cnt = int(it[1]) if it[1] is not None else None
            rep.append((cnt, int(it[2]), int(it[3])))
        if (
            hey_render(n, rep) != payload
            or (n is not None and n > 127)
            or len(rep) > 15
            or any(
                (c is not None and c > 127) or r > 255 or not -32 <= s <= 31 for c, r, s in rep
            )
        ):
            return None
        return n, rep

    # ------------------------------------------------------------ decode

    def decode(self, data: bytes) -> Dec:
        r = BitReader(data)
        head = r.get(8)
        if head >> 5 != VERSION:
            raise Mc5Error("version")
        typ = head & 31
        if typ in (T_ACK, T_ACKW):
            hop = r.get(3)
            orig = -1 if typ == T_ACKW else r.get(16)
            acked = r.get(32 if typ == T_ACKW else ID_BITS)
            return Dec(
                KIND_ACK, "A", typ == T_ACKW, -1, (0, 0, 0), -1, (), "", "", None, acked, hop, orig
            )
        wide = bool(r.get(1))
        msg_id = r.get(32 if wide else ID_BITS)
        flags = (r.get(1), r.get(1), r.get(1))
        offline = r.get(1)
        hop = r.get(3)
        modinfo = (r.get(4), r.get(4), r.get(8)) if self.cfg.keep_mod else None
        path = self._get_path(r)

        def dec(kind: str, ftype: str, dest: str, payload: str, devinfo: Any = None) -> Dec:
            return Dec(
                kind, ftype, wide, msg_id, flags, hop, path, dest, payload, devinfo,
                offline=offline, modinfo=modinfo,
            )  # fmt: skip

        if typ == T_TEXT:
            dest, code = self._get_dest_text(r)
            strip = bool(self.cfg.hey_ack_bin and code == 2 and r.get(1))
            if self.cfg.text_codec:
                dom = "ctrl" if r.get(1) else "chat_core"
                payload = ps(self._tx_dec(dom, r.get_bytes(r.remaining() // 8)))
            else:
                payload = ps(r.get_bytes(r.remaining() // 8))
            if strip:
                payload += "{%03d" % (msg_id & 0x3FF)
            return dec(classify_text(dest, payload), ":", dest, payload)
        if typ == T_TXTACK:
            dest, _ = self._get_dest_text(r)
            word = "rej" if r.get(1) else "ack"
            payload = f"{dest:<9.9}:{word}{r.get(10):03d}"
            return dec(KIND_TXT_ACK, ":", dest, payload)
        if typ == T_POS:
            dest = "*" if r.get(1) == 0 else self._get_ascii(r)
            if self.cfg.pos_mode == "text" or r.get(1) == 0:
                payload = ps(r.get_bytes(r.remaining() // 8))
            else:
                payload = self._dec_pos(r)
            return dec(KIND_POS, "!", dest, payload)
        if typ == T_HEY:
            dest = "HG" if r.get(1) else "H"
            devinfo = None
            if self.cfg.hey_devinfo:
                devinfo = (r.get(8), r.get(8), chr(r.get(8)))
            if self.cfg.hey_ack_bin and r.get(1):
                has_n = r.get(1)
                n = r.get(7)
                rep = []
                for _ in range(r.get(4)):
                    cnt = r.get(7) if r.get(1) else None
                    rssi = r.get(8)
                    rep.append((cnt, rssi, r.get(6) - 32))
                payload = hey_render(n if has_n else None, rep)
            else:
                payload = ps(r.get_bytes(r.remaining() // 8))
            return dec(KIND_HEY, "@", dest, payload, devinfo)
        if typ == T_ATOTHER:
            dest = self._get_ascii(r)
            payload = ps(r.get_bytes(r.remaining() // 8))
            return dec(KIND_AT_OTHER, "@", dest, payload)
        raise Mc5Error("type")

    def _dec_pos(self, r: BitReader) -> str:
        bl, bo = self.pos_bits
        a, b = r.get(bl), r.get(bo)
        if self.cfg.pos_mode == "grid":
            lat_u, lon_u = a - 90 * GRID_UNITS_PER_DEG, b - 180 * GRID_UNITS_PER_DEG
        else:
            lat_u = round(dequantize(a, 180.0, bl) * GRID_UNITS_PER_DEG)
            lon_u = round(dequantize(b, 360.0, bo) * GRID_UNITS_PER_DEG)
        if r.get(1):
            tbl, sym = chr(r.get(8)), chr(r.get(8))
        else:
            tbl, sym = "/", "#"
        alen = r.get(5)
        nlen = r.get(5)
        present = r.get(len(TAIL_ORDER))
        has = {k: bool(present >> (len(TAIL_ORDER) - 1 - i) & 1) for i, k in enumerate(TAIL_ORDER)}
        canon = _canon({k for k in TAIL_ORDER if has[k]})
        order = ""
        if len(canon) >= 2 and r.get(1):
            order = order_decode(r.get(order_perm_bits(len(canon))), canon)
        fields: dict[str, int] = {}
        groups: tuple[int, ...] = ()
        d_bits = ""
        vcode = -1
        for k in TAIL_ORDER:
            if not has[k]:
                continue
            if k in _FIELDS:
                _kind, nbits, off = _FIELDS[k]
                fields[k] = r.get(nbits) - off
            elif k == "R":
                cnt = r.get(3) + 1
                groups = tuple(r.get(GROUP_BITS) for _ in range(cnt))
            elif k == "V":
                vcode = r.get(2)
            elif k == "D":
                d_bits = format(r.get(8), "08b")
        atxt = ps(self._tx_dec("pos_comment", r.get_bytes(alen)))
        name = None if nlen == 0 else ps(r.get_bytes(nlen - 1))
        parts = PosParts(lat_u, lon_u, tbl, sym, atxt, name, fields, vcode, groups, d_bits, has["Y"], order)
        return pos_render(parts)

    # ------------------------------------------------------------ projection

    def expected(self, f: Frame) -> Dec:
        """What the variant keeps of `f` (everything else is dropped by design)."""
        if f.kind == KIND_ACK:
            wide = (f.acked_id & 0x3FF) > COUNTER_MAX
            return Dec(
                KIND_ACK, "A", wide, -1, (0, 0, 0), -1, (), "", "", None,
                f.acked_id if wide else f.acked_id & 0xFFF, f.hop,
                -1 if wide else self.ack_orig_hash(f.acked_id),
            )  # fmt: skip
        wide = (f.msg_id & 0x3FF) > COUNTER_MAX
        devinfo = (f.hw, f.fw, f.fw_sub) if f.kind == KIND_HEY and self.cfg.hey_devinfo else None
        return Dec(
            f.kind,
            f.ftype,
            wide,
            f.msg_id if wide else f.msg_id & 0xFFF,
            (f.flag_s, f.flag_t, f.flag_m),
            f.hop,
            self._view_path(f.path),
            f.dest,
            f.payload,
            devinfo,
            offline=_offline(f),
            modinfo=(f.mod, f.country, f.lasthw) if self.cfg.keep_mod else None,
        )


def _offline(f: Frame) -> int:
    """Flag byte bit 5 `msg_app_offline` (src/aprs_functions.cpp:1027). The log format does not
    print it, so `parse.Frame.msg_app_offline` is always 0 on corpus frames."""
    return int(bool(f.msg_app_offline))


def hey_render(n: int | None, rep: list[tuple[int | None, int, int]]) -> str:
    out = ["R" if n is None else f"R{n};"]
    for cnt, rssi, snr in rep:
        out.append(f"{rssi},{snr};" if cnt is None else f"{cnt},{rssi},{snr};")
    return "".join(out)
