"""Parse one MeshCom console log line into a Frame.

Recognised line shapes (docs/architecture/11-wire-format.md section 1, src/loop_functions.cpp
printBuffer_aprs / printBuffer_ack):

  <stamp> TX-LoRa  070 : xD21E20C9 H04 S1 T0 M01 CALL1,CALL2>*:text HW:03 MOD:8/8 FCS:15BC FW:40:a LH:AB
  <stamp> MH-LoRa: 099 ! x... H01 S0 T0 M01 A,B>*!payload HW:.. MOD:../.. FCS:.... FW:..:. LH:..
  <stamp> [LOG] 061 : x... (same body, plus RSSI/SNR/DUP trailer)     older captures
  <stamp> TX-Lora  012 A xID H83 xACKEDID 01 00                        binary ack, 12 bytes
  <stamp> [LOG] 007 A xID H83 01                                       legacy ack, 7 bytes
  <stamp> [LOG] 000 . x00000000 H02 S0 T0 M00 >. HW:..                 frame that failed to decode
  <stamp> [LOG] ERR rssi=.. snr=.. len=0 ..                            receive error

The logged length is the on-air frame length. For data frames it is rebuilt as
17 + len(path) + len(dest) + len(payload bytes); see FIXED_BYTES.
"""

from __future__ import annotations

import re
from dataclasses import dataclass
from datetime import datetime, timezone

# Fixed bytes of a data frame: type 1, msg_id 4, flags 1, '>' 1, dest terminator 1, payload
# terminator 1, HW 1, MOD 1, FCS 2, FW 1, LASTHW 1, FW sub 1, end marker 1.
HEADER_BYTES = 6  # type + msg_id + flags
SEPARATOR_BYTES = 4  # '>' + dest terminator + payload NUL + end marker
TRAILER_BYTES = 7  # HW + MOD + FCS(2) + FW + LASTHW + FW sub
FIXED_BYTES = HEADER_BYTES + SEPARATOR_BYTES + TRAILER_BYTES  # 17
ACK_LEN = 12
ACK_LEN_LEGACY = 7

# Frame kinds (Frame.kind).
KIND_TXT = "TXT"  # chat text (group, broadcast, direct message)
KIND_TXT_ACK = "TXT_ACK"  # text-level ack/rej answer, payload ends in :ackNNN / :rejNNN
KIND_CTRL = "CTRL"  # control text: {CET} {SET} {MCP} {ping} {pong} RM1 :sto
KIND_POS = "POS"
KIND_HEY = "HEY"
KIND_AT_OTHER = "AT_OTHER"  # '@' frame with a destination other than H / HG
KIND_ACK = "ACK"  # compact binary ack (type 0x41)
KIND_BAD = "BAD"  # '.' placeholder: frame that failed to decode
KIND_OTHER = "OTHER"
KIND_MALFORMED = "MALFORMED"  # structure or call signs do not parse
KIND_RXERR = "RXERR"  # "[LOG] ERR" receive error line

DIR_TX = "TX"
DIR_MH = "MH"

CALL_RE = re.compile(r"^[A-Za-z0-9]{2,9}(?:-\d{1,3})?$")
_HEAD_RE = re.compile(
    r"(?P<tag>TX-LoRa|TX-Lora|MH-LoRa|\[LOG\]):? +(?P<len>\d{3}) (?P<typ>\S) (?P<rest>.*)$",
    re.S,
)
_DATA_RE = re.compile(
    r"x(?P<id>[0-9A-Fa-f]{8}) H(?P<hop>\d{2}) S(?P<s>\d) T(?P<t>\d) M(?P<m>\d{2}) (?P<body>.*)$",
    re.S,
)
_ACK12_RE = re.compile(
    r"x(?P<id>[0-9A-Fa-f]{8}) H(?P<flags>[0-9A-Fa-f]{2}) x(?P<acked>[0-9A-Fa-f]{8}) "
    r"(?P<level>[0-9A-Fa-f]{2}) (?P<term>[0-9A-Fa-f]{2})"
)
_ACK7_RE = re.compile(r"x(?P<id>[0-9A-Fa-f]{8}) H(?P<flags>[0-9A-Fa-f]{2}) (?P<level>[0-9A-Fa-f]{2})")
_TRAIL_RE = re.compile(
    r" HW:(?P<hw>\d+) MOD:(?P<mod>\d+)/(?P<cc>\d+) FCS:(?P<fcs>[0-9A-Fa-f]{4}) "
    r"FW:(?P<fw>\d+):(?P<sub>.) LH:(?P<lh>[0-9A-Fa-f]{2})",
    re.S,
)
_RSSI_RE = re.compile(r" RSSI:(?P<rssi>-?\d+) SNR:(?P<snr>-?\d+)")

_STAMP_ABS_RE = re.compile(
    r"(\d{4})-(\d{2})-(\d{2})[ T](\d{2}):(\d{2}):(\d{2})(?:\.(\d{1,6}))?"
)
_STAMP_BRACKET_RE = re.compile(r"\[(\d{5})\.(\d{2})h\.(\d{2})m\.(\d{2})s\.(\d{3})\]")
_STAMP_TOD_RE = re.compile(r"(\d{2}):(\d{2}):(\d{2})")

_ACK_TEXT_RE = re.compile(r":(?:ack|rej)\d{1,4}\s*$")
_CTRL_PREFIXES = ("{CET}", "{SET}", "{MCP}", "{mcp}", "{ping}", "{pong}", "RM1 ", ":sto")

# Dated-stamp cache: (y, m, d) -> epoch seconds of midnight UTC.
_DAY_CACHE: dict[tuple[int, int, int], int] = {}


def day_epoch(y: int, m: int, d: int) -> int:
    """Epoch seconds of 00:00 UTC for a calendar date; raises ValueError for invalid dates."""
    key = (y, m, d)
    v = _DAY_CACHE.get(key)
    if v is None:
        v = int(datetime(y, m, d, tzinfo=timezone.utc).timestamp())
        _DAY_CACHE[key] = v
    return v


@dataclass(slots=True)
class Frame:
    """One logged LoRa frame."""

    direction: str  # DIR_TX or DIR_MH
    tag: str  # source tag as logged
    length: int  # logged on-air length in bytes
    ftype: str  # type char: ':' '!' '@' 'A' '.'
    msg_id: int
    kind: str = KIND_OTHER
    hop: int = 0  # hop nibble (ACK: low nibble of the flags byte)
    flag_s: int = 0
    flag_t: int = 0
    flag_m: int = 0
    msg_app_offline: int = 0  # flag byte bit 5 (src/aprs_functions.cpp:1027); the log format does not print it
    path: tuple[str, ...] = ()
    dest: str = ""
    payload: str = ""
    payload_bytes: int = 0
    hw: int = -1
    mod: int = -1
    country: int = -1
    fcs: int = -1
    fw: int = -1
    fw_sub: str = ""
    lasthw: int = -1
    acked_id: int = -1  # ACK frames only
    ack_level: int = -1
    len_ok: bool = False  # logged length equals the reconstruction
    abs_ts: float | None = None  # epoch seconds when the line carries a full date
    tod: int | None = None  # seconds of day when the line carries only a time of day
    rssi: int | None = None
    snr: int | None = None

    @property
    def origin(self) -> str:
        return self.path[0] if self.path else ""

    @property
    def relays(self) -> int:
        """Number of relay calls in the path (the originator is not a relay)."""
        return max(len(self.path) - 1, 0)


def parse_stamp(prefix: str) -> tuple[float | None, int | None]:
    """Extract (absolute epoch seconds, time of day seconds) from the text before the tag."""
    m = _STAMP_ABS_RE.search(prefix)
    if m:
        try:
            base = day_epoch(int(m[1]), int(m[2]), int(m[3]))
        except ValueError:
            return None, None
        sec = int(m[4]) * 3600 + int(m[5]) * 60 + int(m[6])
        frac = float("0." + m[7]) if m[7] else 0.0
        return base + sec + frac, sec
    m = _STAMP_BRACKET_RE.search(prefix)
    if m:
        sec = int(m[2]) * 3600 + int(m[3]) * 60 + int(m[4])
        return int(m[1]) * 86400 + sec + int(m[5]) / 1000.0, sec
    m = _STAMP_TOD_RE.search(prefix)
    if m:
        sec = int(m[1]) * 3600 + int(m[2]) * 60 + int(m[3])
        if sec == 0:
            # 00:00:00 is what a node prints before its clock is set; not usable as a time.
            return None, None
        return None, sec
    return None, None


def classify_text(dest: str, payload: str) -> str:
    """Sub-kind of a ':' frame."""
    if payload.startswith(_CTRL_PREFIXES):
        return KIND_CTRL
    if _ACK_TEXT_RE.search(payload) and len(payload) <= 20:
        return KIND_TXT_ACK
    return KIND_TXT


def dest_kind(dest: str) -> str:
    """Aggregate destination kind: broadcast, group, hey, dm."""
    if dest == "*":
        return "broadcast"
    if dest.isdigit():
        return "group"
    if dest in ("H", "HG"):
        return "hey"
    return "dm"


def _hex(s: str) -> int:
    return int(s, 16)


def _valid_addressing(path: tuple[str, ...], dest: str, ftype: str) -> bool:
    if not path or not all(CALL_RE.match(c) for c in path):
        return False
    if ftype == "@":
        return bool(dest) and len(dest) <= 3
    if dest == "*" or dest.isdigit():
        return True
    return bool(CALL_RE.match(dest))


def parse_line(line: str) -> Frame | None:
    """Parse a console log line; None when the line is not a frame line."""
    if "[LOG] ERR" in line:
        abs_ts, tod = parse_stamp(line[: line.index("[LOG] ERR")])
        return Frame(DIR_MH, "[LOG]", 0, "E", 0, kind=KIND_RXERR, abs_ts=abs_ts, tod=tod)
    m = _HEAD_RE.search(line)
    if m is None:
        return None
    tag = m["tag"]
    direction = DIR_TX if tag.startswith("TX-") else DIR_MH
    length = int(m["len"])
    ftype = m["typ"]
    rest = m["rest"].rstrip("\r\n")
    abs_ts, tod = parse_stamp(line[: m.start()])

    if ftype == "A":
        a = _ACK12_RE.match(rest)
        if a and length == ACK_LEN:
            f = Frame(direction, tag, length, "A", _hex(a["id"]), kind=KIND_ACK)
            f.hop = _hex(a["flags"]) & 0x0F
            f.acked_id = _hex(a["acked"])
            f.ack_level = _hex(a["level"])
            f.len_ok = True
        else:
            a7 = _ACK7_RE.match(rest)
            if not (a7 and length == ACK_LEN_LEGACY):
                return Frame(
                    direction, tag, length, "A", 0, kind=KIND_MALFORMED, abs_ts=abs_ts, tod=tod
                )
            f = Frame(direction, tag, length, "A", _hex(a7["id"]), kind=KIND_ACK)
            f.hop = _hex(a7["flags"]) & 0x0F
            f.ack_level = _hex(a7["level"])
            f.len_ok = True
        f.abs_ts, f.tod = abs_ts, tod
        r = _RSSI_RE.search(rest)
        if r:
            f.rssi, f.snr = int(r["rssi"]), int(r["snr"])
        return f

    d = _DATA_RE.match(rest)
    if d is None:
        return Frame(direction, tag, length, ftype, 0, kind=KIND_MALFORMED, abs_ts=abs_ts, tod=tod)
    f = Frame(direction, tag, length, ftype, _hex(d["id"]), abs_ts=abs_ts, tod=tod)
    f.hop = int(d["hop"])
    f.flag_s, f.flag_t, f.flag_m = int(d["s"]), int(d["t"]), int(d["m"])
    body = d["body"]

    if ftype == ".":
        f.kind = KIND_BAD
        return f

    idx = body.rfind(" HW:")
    tm = _TRAIL_RE.match(body, idx) if idx >= 0 else None
    if tm is None:
        f.kind = KIND_MALFORMED
        return f
    f.hw, f.mod, f.country = int(tm["hw"]), int(tm["mod"]), int(tm["cc"])
    f.fcs, f.fw, f.fw_sub, f.lasthw = _hex(tm["fcs"]), int(tm["fw"]), tm["sub"], _hex(tm["lh"])
    r = _RSSI_RE.search(body, tm.end())
    if r:
        f.rssi, f.snr = int(r["rssi"]), int(r["snr"])
    body = body[:idx]

    gt = body.find(">")
    if gt < 0:
        f.kind = KIND_MALFORMED
        return f
    path_str = body[:gt]
    after = body[gt + 1 :]
    j = after.find(ftype)
    if j < 0:
        f.kind = KIND_MALFORMED
        return f
    f.dest = after[:j]
    f.payload = after[j + 1 :]
    f.path = tuple(path_str.split(",")) if path_str else ()
    f.payload_bytes = len(f.payload.encode("utf-8", "surrogateescape"))
    f.len_ok = length == FIXED_BYTES + len(path_str) + len(f.dest) + f.payload_bytes

    if not _valid_addressing(f.path, f.dest, ftype):
        f.kind = KIND_MALFORMED
    elif ftype == ":":
        f.kind = classify_text(f.dest, f.payload)
    elif ftype == "!":
        f.kind = KIND_POS
    elif ftype == "@":
        f.kind = KIND_HEY if f.dest in ("H", "HG") else KIND_AT_OTHER
    else:
        f.kind = KIND_OTHER
    return f
