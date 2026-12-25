"""MeshCom 5 frame codec in Python (reference for the C++ codec of campaign MC5-CODEC-01).

Format: docs/architecture/13-mc5-frame-format.md. A frame is a dict; `encode` and `decode` turn it
into bytes and back, anything the sheet rejects raises `FrameError`.

Keys. Header (types 0-4, 6, 16-31): type call ssid id server track mesh offline targeted hop prio
relays (list of hashes). Type 0: to ackreq kind text. Type 6 (one part of a long text): to ackreq
kind part total text. Type 24 (remote management): to (a station) reply ctr cmd res kind tag (8 bytes)
text (arguments or result text, coded as `kind` says). Type 1: lat lon sym (2 chars) fields (dict keyed as in FIELDS; R list,
K (course, speed), Y 1) extra (list of (number, value), further values) comment name. Type 2: gw hw fw sub (int) salt ncnt
(None = unknown) reports [(count or None, rssi, snr)]. Type 3: heard trunc entries
[(hash, snr, collision)]. Type 4: to rej no. Type 5: type hop id. Other types 16-31: body.
`to` is "all", "group:N", "call:BASE:SSIDCODE", "tag:NAME" or "service:NAME"; text, comment, name,
body are bytes.
"""

from __future__ import annotations

import re
from typing import Any

from .encoders.structure import BitReader, BitWriter, Mc5Error

Frame = dict[str, Any]

VERSION = 4
FRAME_MAX = 255
TEXT_MAX = 195
COUNTER_MAX = 999
EXTRA_MAX = 15
SSID_MAX = 110
EXT_FIRST, EXT_LAST = 16, 31
RM_TYPE = 24
# Command numbers of remote management: the place in RM_COMMAND_LIST of src/rm_commands.h, from 1. Appended, never reordered;
# 0 is "not given" (reply) or invalid (command), 255 is kept. test_mc5_frame.py compares this table with the header.
RM_COMMANDS: tuple[str, ...] = (
    "reboot", "status", "sendpos", "sendtrack", "sync", "gps", "track", "display", "led", "gateway", "mesh", "txpower",
    "setout", "chgled", "radio", "sens", "txq", "mbox", "maxhop", "name", "atxt", "pos", "mh", "net", "upd", "blockcall",
    "pins", "gpio",
)  # fmt: skip
# Optional position fields in wire order (field 0 = highest of 19 bits): key, bits, offset.
FIELDS: tuple[tuple[str, int, int], ...] = (
    ("B", 7, 0), ("A", 18, 4000), ("N", 7, 0), ("P", 14, 0), ("H", 10, 0), ("T", 12, 550),
    ("O", 12, 550), ("F", 14, 500), ("Q", 14, 0), ("G", 17, 0), ("C", 16, 0), ("R", 0, 0),
    ("V", 2, 0), ("U", 14, 0), ("I", 19, 262144), ("D", 8, 0), ("Y", 0, 0), ("S", 8, 0),
    ("K", 0, 0),
)  # fmt: skip
_B37 = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"
_NAME_CHARS = _B37 + "-"
_CALL_RE = re.compile(r"([A-Z0-9]{1,9})(?:-(\d{1,2}))?")
_FITS_KIND2 = re.compile(r"[A-Z0-9]{1,6}(?:-\d{1,2})?")
_BASE_BYTES = frozenset(_B37.encode())
_HEADER_KEYS = (
    "type",
    "call",
    "ssid",
    "id",
    "server",
    "track",
    "mesh",
    "offline",
    "targeted",
    "hop",
    "prio",
    "relays",
)
_BODY_KEYS: dict[int, tuple[str, ...]] = {
    0: ("to", "ackreq", "kind", "text"),
    1: ("lat", "lon", "sym", "fields", "extra", "comment", "name"),
    2: ("gw", "hw", "fw", "sub", "salt", "ncnt", "reports"),
    3: ("heard", "trunc", "entries"),
    4: ("to", "rej", "no"),
    5: ("type", "hop", "id"),
    6: ("to", "ackreq", "kind", "part", "total", "text"),
    24: ("to", "reply", "ctr", "cmd", "res", "kind", "tag", "text"),
}


class FrameError(ValueError):
    """The frame cannot be encoded or the bytes cannot be decoded."""


def _need(cond: bool, why: str) -> None:
    if not cond:
        raise FrameError(why)


# ---------------------------------------------------------------- callsigns


def _base_ok(base: str) -> None:
    _need(
        isinstance(base, str) and re.fullmatch(r"[A-Z0-9]{1,9}", base) is not None, "base callsign"
    )


def call_parse(text: str) -> tuple[str, int]:
    """ "DK5EN-98" -> ("DK5EN", 98). SSID code: none 0, -1..-99 1..99, -00..-09 100..109, -0 110."""
    m = _CALL_RE.fullmatch(text)
    _need(m is not None, "callsign")
    assert m is not None
    s = m[2]
    if s is None:
        return m[1], 0
    if len(s) == 1:
        return m[1], 110 if s == "0" else int(s)
    return m[1], 100 + int(s) if s[0] == "0" else int(s)


def call_format(base: str, code: int) -> str:
    """Reverse of `call_parse`."""
    _base_ok(base)
    _need(isinstance(code, int) and 0 <= code <= SSID_MAX, "ssid code")
    if code == 0:
        return base
    if code == 110:
        return f"{base}-0"
    return f"{base}-{code - 100:02d}" if code >= 100 else f"{base}-{code}"


def call_hash(base: str, code: int, salt: int = 0) -> int:
    """16 bit hash: FNV-1a over salt byte, base, 0x80 + SSID number, folded (h >> 16) ^ (h & 0xFFFF)."""
    _base_ok(base)
    _need(0 <= salt <= 15 and 0 <= code <= SSID_MAX, "hash input")
    num = 0 if code in (0, 110) else code - 100 if code >= 100 else code
    h = 0x811C9DC5
    for b in bytes([salt]) + base.encode("ascii") + bytes([0x80 + num]):
        h = ((h ^ b) * 0x01000193) & 0xFFFFFFFF
    return (h >> 16) ^ (h & 0xFFFF)


# ---------------------------------------------------------------- shared pieces


def _int(v: Any, lo: int, hi: int, why: str) -> int:
    _need(isinstance(v, int) and lo <= v <= hi, why)
    return int(v)


def _bytes(v: Any, limit: int, why: str) -> bytes:
    _need(isinstance(v, (bytes, bytearray)) and len(v) <= limit, why)
    return bytes(v)


def _pad_w(w: BitWriter) -> None:
    w.put(0, -w.n % 8)


def _pad_r(r: BitReader) -> None:
    _need(r.get(-r.pos % 8) == 0, "padding bits")


def _end(r: BitReader) -> None:
    _need(r.remaining() == 0, "bytes after the end of the frame")


def _b37_pack(base: str) -> int:
    _need(1 <= len(base) <= 6 and all(c in _B37 for c in base), "destination callsign")
    v = 0
    for i in range(6):
        v = v * 37 + (_B37.index(base[i]) + 1 if i < len(base) else 0)
    return v


def _b37_unpack(v: int) -> str:
    _need(0 < v < 37**6, "destination callsign value")
    digits = []
    for _ in range(6):
        v, d = divmod(v, 37)
        digits.append(d)
    digits.reverse()
    n = sum(1 for d in digits if d)
    _need(all(digits[:n]), "empty place inside the destination callsign")
    return "".join(_B37[d - 1] for d in digits[:n])


def _name_ok(name: str) -> None:
    _need(
        isinstance(name, str) and 1 <= len(name) <= 15 and all(c in _NAME_CHARS for c in name),
        "name",
    )


def _put_header(w: BitWriter, f: Frame) -> None:
    w.put((VERSION << 5) | f["type"], 8)
    base = f["call"]
    _base_ok(base)
    _need(len(base) <= 9, "sender")
    w.put_bytes(base.encode("ascii"))
    w.put(0x80 + _int(f["ssid"], 0, SSID_MAX, "ssid"), 8)
    fid = _int(f["id"], 0, 0xFFFFFFFF, "id")
    w.put(fid, 32)
    for k in ("server", "track", "mesh", "offline", "targeted"):
        w.put(_int(f[k], 0, 1, k), 1)
    relays = f["relays"]
    _need(isinstance(relays, (list, tuple)) and len(relays) <= 15, "relays")
    hop = _int(f["hop"], 0, 15 if f["targeted"] else 7, "hop")
    _need(not f["targeted"] or hop <= len(relays), "targeted hop above relay count")
    w.put(hop, 4 if f["targeted"] else 3)
    w.put(_int(f["prio"], 0, 3, "prio"), 2)
    w.put(len(relays), 4)
    for h in relays:
        w.put(_int(h, 0, 0xFFFF, "relay hash"), 16)


def _get_header(r: BitReader, t: int) -> Frame:
    f: Frame = {"type": t}
    chars = bytearray()
    while True:
        b = r.get(8)
        if b >= 0x80:
            break
        _need(b in _BASE_BYTES and len(chars) < 9, "sender")
        chars.append(b)
    _need(len(chars) > 0, "sender without a character")
    _need(b - 0x80 <= SSID_MAX, "sender ssid code")
    f["call"], f["ssid"] = chars.decode("ascii"), b - 0x80
    f["id"] = r.get(32)
    for k in ("server", "track", "mesh", "offline", "targeted"):
        f[k] = r.get(1)
    f["hop"] = r.get(4 if f["targeted"] else 3)
    f["prio"] = r.get(2)
    n = r.get(4)
    _need(not f["targeted"] or f["hop"] <= n, "targeted hop above relay count")
    f["relays"] = [r.get(16) for _ in range(n)]
    return f


def _put_dest(w: BitWriter, f: Frame, directed_only: bool) -> str:
    """Write the destination; returns its kind word."""
    to = f["to"]
    _need(isinstance(to, str), "destination")
    kind, _, rest = to.partition(":")
    _need(kind in ("all", "group", "call", "tag", "service"), "destination")
    _need(not directed_only or kind in ("call", "service"), "text ACK destination")
    if kind == "all":
        _need(rest == "", "destination")
        w.put(0, 2)
    elif kind == "group":
        _need(rest.isascii() and rest.isdigit() and rest == str(int(rest)), "group")
        w.put(1, 2)
        w.put(_int(int(rest), 1, 131071, "group"), 17)
    elif kind == "call":
        base, _, code = rest.partition(":")
        _need(code.isascii() and code.isdigit(), "destination ssid")
        w.put(2, 2)
        w.put(_b37_pack(base), 32)
        w.put(_int(int(code), 0, SSID_MAX, "destination ssid"), 7)
    else:
        _name_ok(rest)
        _need(kind == "tag" or _FITS_KIND2.fullmatch(rest) is None, "service name fits kind 2")
        w.put(3, 2)
        w.put(int(kind == "service"), 1)
        w.put(len(rest), 4)
        for c in rest:
            w.put(_NAME_CHARS.index(c), 6)
    return kind


def _get_dest(r: BitReader, directed_only: bool) -> str:
    k = r.get(2)
    if k == 0:
        to = "all"
    elif k == 1:
        g = r.get(17)
        _need(g > 0, "group 0")
        to = f"group:{g}"
    elif k == 2:
        base = _b37_unpack(r.get(32))
        code = r.get(7)
        _need(code <= SSID_MAX, "destination ssid code")
        to = f"call:{base}:{code}"
    else:
        service = r.get(1)
        n = r.get(4)
        _need(n > 0, "name length 0")
        vals = [r.get(6) for _ in range(n)]
        _need(max(vals) < len(_NAME_CHARS), "name character")
        name = "".join(_NAME_CHARS[v] for v in vals)
        _need(not service or _FITS_KIND2.fullmatch(name) is None, "service name fits kind 2")
        to = f"{'service' if service else 'tag'}:{name}"
    _need(not directed_only or to.startswith(("call:", "service:")), "text ACK destination")
    return to


# ---------------------------------------------------------------- encode


def encode(f: Frame) -> bytes:
    """Frame dict -> bytes. Raises FrameError for any value or combination the sheet rejects."""
    try:
        out = _encode(f)
    except (Mc5Error, KeyError, TypeError, AttributeError, ValueError, IndexError) as exc:
        if isinstance(exc, FrameError):
            raise
        raise FrameError(f"cannot encode: {type(exc).__name__}") from exc
    _need(len(out) <= FRAME_MAX, "frame above 255 bytes")
    return out


def _encode(f: Frame) -> bytes:
    t = _int(f["type"], 0, EXT_LAST, "type")
    _need(t <= 6 or t >= EXT_FIRST, "type")
    w = BitWriter()
    if t == 5:
        w.put((VERSION << 5) | t, 8)
        w.put(_int(f["hop"], 0, 7, "hop"), 3)
        w.put(_int(f["id"], 0, 0xFFFFFFFF, "id"), 32)
        _pad_w(w)
        return w.to_bytes()
    _put_header(w, f)
    tail = b""
    if t in (0, 6):
        kind = _put_dest(w, f, False)
        ack = _int(f["ackreq"], 0, 1, "ackreq")
        if kind in ("call", "service"):
            _need(not (ack and (f["id"] & 0x3FF) > COUNTER_MAX), "ACK request above counter 999")
            w.put(ack, 1)
        else:
            _need(not ack, "ACK request without personal destination")
        tk = _int(f["kind"], 0, 3, "text kind")
        w.put(tk, 2)
        if t == 6:
            total = _int(f["total"], 2, 16, "total parts")
            part = _int(f["part"], 1, total, "part number")
            _need((f["id"] & 0x3FF) <= COUNTER_MAX, "long text part above counter 999")
            w.put(part - 1, 4)
            w.put(total - 1, 4)
        tail = _bytes(f["text"], TEXT_MAX, "text")
        _need(tk == 0 and t == 0 or tail != b"", "empty coded text or empty part")
    elif t == RM_TYPE:
        _pad_w(w)
        _need(_put_dest(w, f, False) == "call", "remote management destination")
        reply = _int(f["reply"], 0, 1, "reply")
        w.put(reply, 1)
        w.put(_int(f["ctr"], 0, 0xFFFFFFFF, "counter"), 32)
        cmd = _int(f["cmd"], 0, 255, "command number")
        res = _int(f["res"], 0, 1, "result")
        _need(reply or (cmd >= 1 and res == 0), "command number 0 or result in a command")
        w.put(cmd, 8)
        w.put(res, 2)
        tk = _int(f["kind"], 0, 3, "text kind")
        w.put(tk, 2)
        _pad_w(w)
        tag = _bytes(f["tag"], 8, "tag")
        _need(len(tag) == 8, "tag")
        w.put_bytes(tag)
        tail = _bytes(f["text"], TEXT_MAX, "text")
        _need(bool(tail) or (tk == 0 and not reply), "empty coded text or empty result")
    elif t == 1:
        tail = _put_position(w, f)
    elif t == 2:
        _put_hey(w, f)
    elif t == 3:
        _need(
            not f["targeted"] and f["hop"] == 0 and not f["relays"],
            "neighbour report must not be relayed",
        )
        w.put(_int(f["heard"], 0, 127, "heard"), 7)
        w.put(_int(f["trunc"], 0, 1, "trunc"), 1)
        ents = f["entries"]
        _need(len(ents) <= 8, "entries")
        w.put(len(ents), 4)
        for h, snr, coll in ents:
            w.put(_int(h, 0, 0xFFFF, "hash"), 16)
            w.put(_int(snr, -128, 127, "snr") + 128, 8)
            w.put(_int(coll, 0, 1, "collision"), 1)
    elif t == 4:
        _put_dest(w, f, True)
        w.put(_int(f["rej"], 0, 1, "rej"), 1)
        w.put(_int(f["no"], 0, COUNTER_MAX, "number"), 10)
    else:
        tail = _bytes(f["body"], TEXT_MAX, "body")
    _pad_w(w)
    w.put_bytes(tail)
    return w.to_bytes()


def _put_hey(w: BitWriter, f: Frame) -> None:
    w.put(_int(f["gw"], 0, 1, "gw"), 1)
    w.put(_int(f["hw"], 0, 255, "hw"), 8)
    w.put(_int(f["fw"], 0, 255, "fw"), 8)
    w.put(_int(f["sub"], 0x21, 0x7E, "firmware letter"), 8)
    w.put(_int(f["salt"], 0, 15, "salt"), 4)
    if f["ncnt"] is None:
        w.put(0, 1)
    else:
        w.put(1, 1)
        w.put(_int(f["ncnt"], 0, 127, "neighbours"), 7)
    reps = f["reports"]
    _need(len(reps) <= 15, "reports")
    w.put(len(reps), 4)
    for cnt, rssi, snr in reps:
        if cnt is None:
            w.put(0, 1)
        else:
            w.put(1, 1)
            w.put(_int(cnt, 0, 127, "report count"), 7)
        w.put(_int(rssi, 0, 255, "rssi"), 8)
        w.put(_int(snr, -32, 31, "snr") + 32, 6)


def _put_position(w: BitWriter, f: Frame) -> bytes:
    w.put(_int(f["lat"], -540000, 540000, "latitude") + 540000, 21)
    w.put(_int(f["lon"], -1080000, 1080000, "longitude") + 1080000, 22)
    sym = f["sym"]
    _need(
        isinstance(sym, str) and len(sym) == 2 and all(0x21 <= ord(c) <= 0x7E for c in sym),
        "symbol",
    )
    if sym == "/#":
        w.put(0, 1)
    else:
        w.put(1, 1)
        w.put(ord(sym[0]), 8)
        w.put(ord(sym[1]), 8)
    comment = _bytes(f["comment"], 31, "comment")
    name = _bytes(f["name"], 31, "name")
    w.put(len(comment), 5)
    w.put(len(name), 5)
    fields = f["fields"]
    _need(set(fields) <= {k for k, _, _ in FIELDS}, "unknown position field")
    present = 0
    for i, (k, _, _) in enumerate(FIELDS):
        if k in fields:
            present |= 1 << (18 - i)
    w.put(present, 19)
    extra = f["extra"]
    _need(isinstance(extra, (list, tuple)) and len(extra) <= EXTRA_MAX, "further values")
    w.put(int(len(extra) > 0), 1)
    for k, bits, off in FIELDS:
        if k not in fields:
            continue
        v = fields[k]
        if k == "R":
            _need(isinstance(v, (list, tuple)) and 1 <= len(v) <= 6, "groups")
            w.put(len(v) - 1, 3)
            for g in v:
                w.put(_int(g, 1, 131071, "group"), 17)
        elif k == "K":
            _need(len(v) == 2, "course and speed")
            w.put(_int(v[0], 0, 359, "course"), 9)
            w.put(_int(v[1], 0, 1023, "speed"), 10)
        elif k == "Y":
            _need(v == 1, "flag Y")
        elif k == "V":
            w.put(_int(v, 1, 3, "sensor block version"), 2)
        else:
            w.put(_int(v, -off, (1 << bits) - 1 - off, k) + off, bits)
    if extra:
        w.put(len(extra), 4)
        last = 0
        for no, val in extra:
            _need(_int(no, 1, 63, "value number") > last, "value numbers not ascending")
            last = no
            _int(val, -(1 << 31), (1 << 31) - 1, "further value")
            nbytes = next(n for n in (1, 2, 3, 4) if -(1 << (8 * n - 1)) <= val < 1 << (8 * n - 1))
            w.put(no, 6)
            w.put(nbytes - 1, 2)
            w.put(val & ((1 << (8 * nbytes)) - 1), 8 * nbytes)
    return comment + name


# ---------------------------------------------------------------- decode


def decode(data: bytes) -> Frame:
    """Bytes -> frame dict. Raises FrameError for anything the sheet rejects."""
    try:
        return _decode(bytes(data))
    except FrameError:
        raise
    except Mc5Error as exc:
        raise FrameError(str(exc)) from exc


def _decode(data: bytes) -> Frame:
    _need(1 <= len(data) <= FRAME_MAX, "frame length")
    _need(data[0] >> 5 == VERSION, "unknown version")
    t = data[0] & 31
    _need(t <= 6 or t >= EXT_FIRST, "type to drop")
    r = BitReader(data)
    r.get(8)
    if t == 5:
        f: Frame = {"type": t, "hop": r.get(3), "id": r.get(32)}
        _pad_r(r)
        _end(r)
        return f
    f = _get_header(r, t)
    if t in (0, 6):
        f["to"] = _get_dest(r, False)
        f["ackreq"] = 0
        if f["to"].startswith(("call:", "service:")):
            f["ackreq"] = r.get(1)
            _need(
                not (f["ackreq"] and (f["id"] & 0x3FF) > COUNTER_MAX),
                "ACK request above counter 999",
            )
        f["kind"] = r.get(2)
        if t == 6:
            f["part"], f["total"] = r.get(4) + 1, r.get(4) + 1
            _need(2 <= f["total"] and f["part"] <= f["total"], "part numbers")
            _need((f["id"] & 0x3FF) <= COUNTER_MAX, "long text part above counter 999")
        _pad_r(r)
        f["text"] = r.get_bytes(r.remaining() // 8)
        _need(len(f["text"]) <= TEXT_MAX, "text above 195 bytes")
        _need(f["kind"] == 0 and t == 0 or f["text"] != b"", "empty coded text or empty part")
    elif t == RM_TYPE:
        _pad_r(r)
        f["to"] = _get_dest(r, False)
        _need(f["to"].startswith("call:"), "remote management destination")
        f["reply"], f["ctr"], f["cmd"], f["res"], f["kind"] = (
            r.get(1),
            r.get(32),
            r.get(8),
            r.get(2),
            r.get(2),
        )
        _need(f["res"] <= 1 and (f["reply"] or (f["cmd"] >= 1 and f["res"] == 0)), "command fields")
        _pad_r(r)
        f["tag"] = r.get_bytes(8)
        f["text"] = r.get_bytes(r.remaining() // 8)
        _need(len(f["text"]) <= TEXT_MAX, "text above 195 bytes")
        _need(
            bool(f["text"]) or (f["kind"] == 0 and not f["reply"]),
            "empty coded text or empty result",
        )
    elif t == 1:
        _get_position(r, f)
    elif t == 2:
        _get_hey(r, f)
    elif t == 3:
        _need(
            not f["targeted"] and f["hop"] == 0 and not f["relays"],
            "neighbour report must not be relayed",
        )
        f["heard"] = r.get(7)
        f["trunc"] = r.get(1)
        n = r.get(4)
        _need(n <= 8, "entry count")
        f["entries"] = [(r.get(16), r.get(8) - 128, r.get(1)) for _ in range(n)]
        _pad_r(r)
        _end(r)
    elif t == 4:
        f["to"] = _get_dest(r, True)
        f["rej"] = r.get(1)
        f["no"] = r.get(10)
        _need(f["no"] <= COUNTER_MAX, "number above 999")
        _pad_r(r)
        _end(r)
    else:
        _pad_r(r)
        f["body"] = r.get_bytes(r.remaining() // 8)
        _need(len(f["body"]) <= TEXT_MAX, "body above 195 bytes")
    return f


def _get_hey(r: BitReader, f: Frame) -> None:
    f["gw"] = r.get(1)
    f["hw"] = r.get(8)
    f["fw"] = r.get(8)
    f["sub"] = r.get(8)
    _need(0x21 <= f["sub"] <= 0x7E, "firmware letter")
    f["salt"] = r.get(4)
    f["ncnt"] = r.get(7) if r.get(1) else None
    reps = []
    for _ in range(r.get(4)):
        cnt = r.get(7) if r.get(1) else None
        reps.append((cnt, r.get(8), r.get(6) - 32))
    f["reports"] = reps
    _pad_r(r)
    _end(r)


def _get_position(r: BitReader, f: Frame) -> None:
    lat = r.get(21) - 540000
    lon = r.get(22) - 1080000
    _need(abs(lat) <= 540000 and abs(lon) <= 1080000, "coordinate range")
    f["lat"], f["lon"] = lat, lon
    if r.get(1):
        a, b = r.get(8), r.get(8)
        _need(0x21 <= a <= 0x7E and 0x21 <= b <= 0x7E and (a, b) != (0x2F, 0x23), "symbol")
        f["sym"] = chr(a) + chr(b)
    else:
        f["sym"] = "/#"
    clen, nlen = r.get(5), r.get(5)
    present = r.get(19)
    more = r.get(1)
    fields: dict[str, Any] = {}
    for i, (k, bits, off) in enumerate(FIELDS):
        if not present >> (18 - i) & 1:
            continue
        if k == "R":
            n = r.get(3) + 1
            _need(n <= 6, "more than 6 groups")
            fields[k] = [r.get(17) for _ in range(n)]
            _need(all(fields[k]), "group 0")
        elif k == "K":
            course = r.get(9)
            _need(course <= 359, "course above 359")
            fields[k] = (course, r.get(10))
        elif k == "Y":
            fields[k] = 1
        elif k == "V":
            fields[k] = r.get(2)
            _need(fields[k] != 0, "sensor block version 0")
        else:
            fields[k] = r.get(bits) - off
    f["fields"] = fields
    f["extra"] = _get_extra(r) if more else []
    _pad_r(r)
    _need(r.remaining() == 8 * (clen + nlen), "comment and name length")
    f["comment"] = r.get_bytes(clen)
    f["name"] = r.get_bytes(nlen)


def _get_extra(r: BitReader) -> list[tuple[int, int]]:
    n = r.get(4)
    _need(n >= 1, "further values: count 0")
    out: list[tuple[int, int]] = []
    for _ in range(n):
        no, nbytes = r.get(6), r.get(2) + 1
        _need(no > (out[-1][0] if out else 0), "value numbers not ascending")
        raw = r.get(8 * nbytes)
        val = raw - (1 << 8 * nbytes) if raw >> (8 * nbytes - 1) else raw
        if nbytes > 1:  # the next smaller width would have held it
            _need(
                not -(1 << (8 * nbytes - 9)) <= val < 1 << (8 * nbytes - 9),
                "width not the smallest",
            )
        out.append((no, val))
    return out


# ---------------------------------------------------------------- text form


def _hex(b: bytes) -> str:
    return b.hex().upper() or "-"


def _fields_text(fields: dict[str, Any]) -> str:
    out = []
    for k, _, _ in FIELDS:
        if k not in fields:
            continue
        v = fields[k]
        if k == "R":
            out.append("R:" + "/".join(str(g) for g in v))
        elif k == "K":
            out.append(f"K:{v[0]}/{v[1]}")
        elif k == "Y":
            out.append("Y")
        else:
            out.append(f"{k}:{v}")
    return ",".join(out) or "-"


def _keys(f: Frame) -> tuple[str, ...]:
    t = f["type"]
    if t == 5:
        return _BODY_KEYS[5]
    return _HEADER_KEYS + _BODY_KEYS.get(t, ("body",))


def text_line(f: Frame) -> str:
    """key=value form of a frame, keys in the order of test/golden/mc5/hand.txt."""
    out = []
    try:
        for k in _keys(f):
            v = f[k]
            if k == "relays":
                s = ",".join(f"{h:04X}" for h in v) or "-"
            elif k in ("text", "comment", "name", "body", "tag"):
                s = _hex(v)
            elif k == "sym":
                s = v.encode("ascii").hex().upper()
            elif k == "sub":
                s = f"{v:02X}"
            elif k == "fields":
                s = _fields_text(v)
            elif k == "extra":
                s = ",".join(f"{no}:{val}" for no, val in v) or "-"
            elif k == "ncnt":
                s = "-" if v is None else str(v)
            elif k == "reports":
                s = ",".join(f"{'-' if c is None else c}/{r}/{n}" for c, r, n in v) or "-"
            elif k == "entries":
                s = ",".join(f"{h:04X}/{n}/{c}" for h, n, c in v) or "-"
            else:
                s = str(v)
            out.append(f"{k}={s}")
    except (KeyError, TypeError, ValueError) as exc:
        raise FrameError(f"cannot format: {type(exc).__name__}") from exc
    return " ".join(out)


def _unhex(s: str) -> bytes:
    return b"" if s == "-" else bytes.fromhex(s)


def _parse_fields(s: str) -> dict[str, Any]:
    out: dict[str, Any] = {}
    if s == "-":
        return out
    for item in s.split(","):
        k, _, v = item.partition(":")
        if k == "R":
            out[k] = [int(x) for x in v.split("/")]
        elif k == "K":
            a, b = v.split("/")
            out[k] = (int(a), int(b))
        elif k == "Y":
            _need(v == "", "flag Y")
            out[k] = 1
        else:
            out[k] = int(v)
        _need(k in {x for x, _, _ in FIELDS}, "unknown position field")
    return out


def parse_text(s: str) -> Frame:
    """Inverse of `text_line`; the keys must be exactly those of the frame type, in order."""
    try:
        toks = [t.partition("=") for t in s.split(" ")]
        kv = {k: v for k, _, v in toks}
        _need(len(kv) == len(toks) and all(sep for _, sep, _ in toks), "key=value tokens")
        t = int(kv["type"])
        _need(0 <= t <= EXT_LAST and t not in range(7, EXT_FIRST), "type")
        _need([k for k, _, _ in toks] == list(_keys({"type": t})), "keys or key order")
        f: Frame = {}
        for k in _keys({"type": t}):
            v = kv[k]
            if k == "relays":
                f[k] = [] if v == "-" else [int(h, 16) for h in v.split(",")]
            elif k == "sub":
                f[k] = int(v, 16)
            elif k in ("text", "comment", "name", "body", "tag"):
                f[k] = _unhex(v)
            elif k == "sym":
                f[k] = bytes.fromhex(v).decode("ascii")
            elif k in ("to", "call"):
                f[k] = v
            elif k == "fields":
                f[k] = _parse_fields(v)
            elif k == "extra":
                f[k] = [] if v == "-" else [_extra(x) for x in v.split(",")]
            elif k == "ncnt":
                f[k] = None if v == "-" else int(v)
            elif k == "reports":
                f[k] = [] if v == "-" else [_report(x) for x in v.split(",")]
            elif k == "entries":
                f[k] = [] if v == "-" else [_entry(x) for x in v.split(",")]
            else:
                f[k] = int(v)
        return f
    except (ValueError, KeyError) as exc:
        if isinstance(exc, FrameError):
            raise
        raise FrameError(f"cannot parse: {type(exc).__name__}") from exc


def _report(s: str) -> tuple[int | None, int, int]:
    c, r, n = s.split("/")
    return (None if c == "-" else int(c)), int(r), int(n)


def _extra(s: str) -> tuple[int, int]:
    no, val = s.split(":")
    return int(no), int(val)


def _entry(s: str) -> tuple[int, int, int]:
    h, n, c = s.split("/")
    return int(h, 16), int(n), int(c)


def parse_line(line: str) -> tuple[bytes, Frame]:
    """Vector line `<frame hex>|<key=value ...>` -> (bytes, frame)."""
    hexpart, sep, rest = line.partition("|")
    _need(bool(sep), "no separator")
    try:
        data = bytes.fromhex(hexpart)
    except ValueError as exc:
        raise FrameError("hex") from exc
    return data, parse_text(rest)


def vector_line(f: Frame) -> str:
    """Frame dict -> vector line."""
    return f"{encode(f).hex().upper()}|{text_line(f)}"
