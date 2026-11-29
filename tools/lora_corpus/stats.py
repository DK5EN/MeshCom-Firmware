"""Aggregate counters over Frames and the JSON summary.

Everything kept here is a counter, a histogram or a set of hashes. No message text, no call sign
and no file name reaches the summary.

Populations (per direction TX = sent by the capturing node, MH = heard):
  events    every logged frame after file-level deduplication ("transmissions" as logged)
  messages  the first frame seen per (origin, msg_id, type); "distinct messages"
Size, byte breakdown and airtime are kept for both. The payload studies (text, position, HEY,
repeats) run on the messages population only, so a frame heard by ten nodes counts once.
"""

from __future__ import annotations

import hashlib
import math
import re
from collections import Counter
from dataclasses import dataclass, field

from .parse import (
    DIR_MH,
    DIR_TX,
    FIXED_BYTES,
    HEADER_BYTES,
    KIND_ACK,
    KIND_AT_OTHER,
    KIND_BAD,
    KIND_CTRL,
    KIND_HEY,
    KIND_MALFORMED,
    KIND_OTHER,
    KIND_POS,
    KIND_RXERR,
    KIND_TXT,
    KIND_TXT_ACK,
    SEPARATOR_BYTES,
    TRAILER_BYTES,
    Frame,
    dest_kind,
)
from .toa import (
    MC_BW_HZ,
    MC_CR_DEN,
    MC_PREAMBLE,
    MC_PREAMBLE_FALLBACK,
    MC_SF,
    TOA_S,
    TOA_S_P32,
    lora_toa_s,
    toa_for,
)

KINDS = (
    KIND_TXT,
    KIND_TXT_ACK,
    KIND_CTRL,
    KIND_POS,
    KIND_HEY,
    KIND_AT_OTHER,
    KIND_ACK,
    KIND_BAD,
    KIND_OTHER,
)
TEXT_KINDS = (KIND_TXT, KIND_TXT_ACK, KIND_CTRL)

_POS_HEAD_RE = re.compile(r"(\d{4}\.\d{2}[NS])(.)(\d{5}\.\d{2}[EW])(.)")
_TAIL_START_RE = re.compile(r"/(?:[A-Z]=|N[1-9])")
_TAIL_TOKEN_RE = re.compile(r"/(?:([A-Z])=([^/]*)|N(\d+))")
_ACK_REQ_RE = re.compile(r"\{\d{3}\}?$")

# Emoji and pictograph blocks (not exhaustive; covers what shows up in chat text).
_EMOJI_RANGES = (
    (0x1F000, 0x1FAFF),
    (0x2600, 0x27BF),
    (0x2B00, 0x2BFF),
    (0x2190, 0x21FF),
    (0x2300, 0x23FF),
    (0xFE00, 0xFE0F),
    (0x200D, 0x200D),
    (0x20E3, 0x20E3),
    (0xE0020, 0xE007F),
)


def is_emoji(ch: str) -> bool:
    cp = ord(ch)
    if cp < 0x2190:
        return False
    return any(lo <= cp <= hi for lo, hi in _EMOJI_RANGES)


def phash(text: str) -> int:
    return int.from_bytes(
        hashlib.blake2b(text.encode("utf-8", "surrogateescape"), digest_size=8).digest(), "little"
    )


# ---------------------------------------------------------------- histogram helpers


def percentile(hist: Counter[int], p: float) -> int:
    """Nearest-rank percentile of an integer histogram."""
    total = sum(hist.values())
    if total == 0:
        return 0
    rank = max(1, math.ceil(p / 100.0 * total))
    acc = 0
    for k in sorted(hist):
        acc += hist[k]
        if acc >= rank:
            return k
    return max(hist)


def hist_summary(hist: Counter[int]) -> dict[str, float]:
    n = sum(hist.values())
    if n == 0:
        return {"n": 0}
    total = sum(k * v for k, v in hist.items())
    return {
        "n": n,
        "min": min(hist),
        "p50": percentile(hist, 50),
        "p90": percentile(hist, 90),
        "p99": percentile(hist, 99),
        "max": max(hist),
        "mean": round(total / n, 2),
    }


def _share(part: float, whole: float) -> float:
    return round(part / whole, 4) if whole else 0.0


def entropy_bits(freq: Counter) -> float:
    total = sum(freq.values())
    if not total:
        return 0.0
    return -sum(c / total * math.log2(c / total) for c in freq.values() if c)


# ---------------------------------------------------------------- per-kind counters


@dataclass
class KindStats:
    """Size, byte breakdown and path counters for one frame kind."""

    n: int = 0
    n_ok: int = 0  # frames whose logged length matches the reconstruction
    len_hist: Counter = field(default_factory=Counter)
    sum_path: int = 0
    sum_dest: int = 0
    sum_payload: int = 0
    sum_len_ok: int = 0
    path_n_hist: Counter = field(default_factory=Counter)
    path_bytes_hist: Counter = field(default_factory=Counter)
    call_len_hist: Counter = field(default_factory=Counter)
    call_base_hist: Counter = field(default_factory=Counter)  # call sign length without -SSID
    ssid_hist: Counter = field(default_factory=Counter)  # digits of the SSID, 0 = none
    dest_kinds: Counter = field(default_factory=Counter)
    payload_hist: Counter = field(default_factory=Counter)
    by_pathn: dict = field(default_factory=dict)  # path calls -> [n, sum len, sum payload]

    def add(self, f: Frame) -> None:
        self.n += 1
        self.len_hist[f.length] += 1
        if f.kind == KIND_BAD:
            return
        if f.kind == KIND_ACK:
            self.n_ok += 1
            self.sum_len_ok += f.length
            return
        self.dest_kinds[dest_kind(f.dest)] += 1
        pn = len(f.path)
        self.path_n_hist[pn] += 1
        path_bytes = sum(len(c) for c in f.path) + max(pn - 1, 0)
        self.path_bytes_hist[path_bytes] += 1
        for c in f.path:
            self.call_len_hist[len(c)] += 1
            base, _, ssid = c.partition("-")
            self.call_base_hist[len(base)] += 1
            self.ssid_hist[len(ssid)] += 1
        self.payload_hist[f.payload_bytes] += 1
        row = self.by_pathn.setdefault(pn, [0, 0, 0])
        row[0] += 1
        row[1] += f.length
        row[2] += f.payload_bytes
        if f.len_ok:
            self.n_ok += 1
            self.sum_len_ok += f.length
            self.sum_path += path_bytes
            self.sum_dest += len(f.dest)
            self.sum_payload += f.payload_bytes


def _toa_of_hist(hist: Counter) -> float:
    return sum(v * toa_for(k) for k, v in hist.items())


def kind_summary(ks: KindStats, all_bytes: int, all_toa: float, is_ack: bool = False) -> dict:
    n_bytes = sum(k * v for k, v in ks.len_hist.items())
    toa = _toa_of_hist(ks.len_hist)
    out: dict = {
        "frames": ks.n,
        "length_bytes": hist_summary(ks.len_hist),
        "bytes_total": n_bytes,
        "bytes_share": _share(n_bytes, all_bytes),
        "airtime_s_total": round(toa, 1),
        "airtime_share": _share(toa, all_toa),
        "airtime_s_mean_per_frame": round(toa / ks.n, 4) if ks.n else 0,
        "length_matches_reconstruction": _share(ks.n_ok, ks.n),
    }
    if ks.n_ok and not is_ack:
        k = ks.n_ok
        mean_len = ks.sum_len_ok / k
        parts = {
            "header_type_id_flags": HEADER_BYTES,
            "separators": SEPARATOR_BYTES,
            "trailer_hw_mod_fcs_fw_lh": TRAILER_BYTES,
            "path": ks.sum_path / k,
            "dest": ks.sum_dest / k,
            "payload": ks.sum_payload / k,
        }
        out["breakdown_mean_bytes"] = {a: round(b, 2) for a, b in parts.items()}
        out["breakdown_share_of_frame"] = {a: _share(b, mean_len) for a, b in parts.items()}
        out["breakdown_mean_frame_bytes"] = round(mean_len, 2)
        out["fixed_bytes_per_frame"] = FIXED_BYTES
        out["non_payload_share"] = _share(mean_len - parts["payload"], mean_len)
        out["path_dest_trailer_share"] = _share(
            mean_len - parts["payload"] - HEADER_BYTES - SEPARATOR_BYTES, mean_len
        )
    if ks.path_n_hist and not is_ack:
        out["path_calls"] = hist_summary(ks.path_n_hist)
        out["path_bytes"] = hist_summary(ks.path_bytes_hist)
        out["callsign_length"] = hist_summary(ks.call_len_hist)
        out["callsign_base_length"] = hist_summary(ks.call_base_hist)
        out["callsign_length_histogram"] = {
            str(k): ks.call_len_hist[k] for k in sorted(ks.call_len_hist)
        }
        out["callsign_with_ssid_share"] = _share(
            sum(v for k, v in ks.ssid_hist.items() if k), sum(ks.ssid_hist.values())
        )
        calls = sum(ks.call_len_hist.values())
        csum = sum(k * v for k, v in ks.call_len_hist.items())
        out["bytes_per_added_hop_mean"] = round(csum / calls + 1, 2) if calls else 0
        out["path_calls_histogram"] = {
            str(k): ks.path_n_hist[k] for k in sorted(ks.path_n_hist) if k <= 12
        }
        out["destination_kinds"] = {
            k: _share(v, sum(ks.dest_kinds.values())) for k, v in ks.dest_kinds.most_common()
        }
        out["payload_bytes"] = hist_summary(ks.payload_hist)
        out["mean_length_by_path_calls"] = {
            str(pn): round(r[1] / r[0], 1) for pn, r in sorted(ks.by_pathn.items()) if pn <= 8
        }
        out["mean_payload_by_path_calls"] = {
            str(pn): round(r[2] / r[0], 1) for pn, r in sorted(ks.by_pathn.items()) if pn <= 8
        }
        out["frames_by_path_calls"] = {
            str(pn): r[0] for pn, r in sorted(ks.by_pathn.items()) if pn <= 8
        }
    return out


# ---------------------------------------------------------------- payload studies


@dataclass
class TextStats:
    """Chat text payloads (kind TXT)."""

    n: int = 0
    bytes_hist: Counter = field(default_factory=Counter)
    chars_hist: Counter = field(default_factory=Counter)
    ascii_frames: int = 0
    emoji_frames: int = 0
    non_ascii_frames: int = 0
    invalid_utf8_frames: int = 0
    sum_bytes: int = 0
    non_ascii_bytes: int = 0
    char_freq: Counter = field(default_factory=Counter)
    byte_freq: Counter = field(default_factory=Counter)
    ack_req: int = 0
    dm_frames: int = 0
    dm_ack_req: int = 0

    def add(self, f: Frame) -> None:
        p = f.payload
        self.n += 1
        raw = p.encode("utf-8", "surrogateescape")
        self.bytes_hist[len(raw)] += 1
        self.sum_bytes += len(raw)
        self.byte_freq.update(raw)
        invalid = any(0xDC80 <= ord(c) <= 0xDCFF for c in p) if not p.isascii() else False
        clean = p if not invalid else raw.decode("latin-1")
        self.chars_hist[len(clean)] += 1
        self.char_freq.update(clean)
        if p.isascii():
            self.ascii_frames += 1
        else:
            self.non_ascii_frames += 1
            self.non_ascii_bytes += sum(1 for b in raw if b >= 0x80)
            if invalid:
                self.invalid_utf8_frames += 1
            if any(is_emoji(c) for c in clean):
                self.emoji_frames += 1
        req = bool(_ACK_REQ_RE.search(p))
        self.ack_req += req
        if dest_kind(f.dest) == "dm":
            self.dm_frames += 1
            self.dm_ack_req += req

    def summary(self) -> dict:
        total_chars = sum(self.char_freq.values())
        classes = Counter()
        emoji_chars = 0
        for ch, c in self.char_freq.items():
            if ch.isascii():
                if ch.isalpha():
                    classes["ascii_letter"] += c
                elif ch.isdigit():
                    classes["digit"] += c
                elif ch == " ":
                    classes["space"] += c
                else:
                    classes["ascii_punct_other"] += c
            elif is_emoji(ch):
                emoji_chars += c
                classes["emoji_or_symbol"] += c
            else:
                classes["non_ascii_letter_or_other"] += c
        ranked = self.char_freq.most_common()
        cum = 0
        cover = {}
        for i, (_, c) in enumerate(ranked, 1):
            cum += c
            if i in (16, 32, 64, 96):
                cover[f"top_{i}_chars_share"] = _share(cum, total_chars)
        top = [
            {"char": _printable(ch), "share": _share(c, total_chars)} for ch, c in ranked[:25]
        ]
        return {
            "frames": self.n,
            "payload_bytes": hist_summary(self.bytes_hist),
            "payload_chars": hist_summary(self.chars_hist),
            "ascii_only_frame_share": _share(self.ascii_frames, self.n),
            "non_ascii_frame_share": _share(self.non_ascii_frames, self.n),
            "emoji_frame_share": _share(self.emoji_frames, self.n),
            "invalid_utf8_frame_share": _share(self.invalid_utf8_frames, self.n),
            "non_ascii_byte_share": _share(self.non_ascii_bytes, self.sum_bytes),
            "emoji_char_share": _share(emoji_chars, total_chars),
            "char_class_share": {k: _share(v, total_chars) for k, v in classes.most_common()},
            "distinct_chars": len(self.char_freq),
            "char_coverage": cover,
            "top_chars": top,
            "entropy_bits_per_char_order0": round(entropy_bits(self.char_freq), 3),
            "entropy_bits_per_byte_order0": round(entropy_bits(self.byte_freq), 3),
            "ack_request_suffix_share": _share(self.ack_req, self.n),
            "dm_frame_share": _share(self.dm_frames, self.n),
            "dm_ack_request_share": _share(self.dm_ack_req, self.dm_frames),
        }


def _printable(ch: str) -> str:
    """Printable label for a character in the aggregate frequency table."""
    if ch == " ":
        return "<space>"
    if ch.isascii() and ch.isprintable():
        return ch
    return f"U+{ord(ch):04X}"


@dataclass
class PosStats:
    """Position payloads: lat/lon/symbol head, comment, name and the /X= tail."""

    n: int = 0
    parsed: int = 0
    payload_bytes: int = 0
    head_bytes: int = 0
    atxt_bytes: int = 0
    name_bytes: int = 0
    tail_bytes: int = 0
    with_tail: int = 0
    with_atxt: int = 0
    with_name: int = 0
    tail_hist: Counter = field(default_factory=Counter)
    key_n: Counter = field(default_factory=Counter)
    key_bytes: Counter = field(default_factory=Counter)
    digits: int = 0
    chars: int = 0
    tail_digits: int = 0
    tail_chars: int = 0

    def add(self, f: Frame) -> None:
        p = f.payload
        self.n += 1
        self.payload_bytes += f.payload_bytes
        m = _POS_HEAD_RE.match(p)
        if m is None:
            return
        self.parsed += 1
        self.head_bytes += m.end()
        rest = p[m.end() :]
        t = _TAIL_START_RE.search(rest)
        comment, tail = (rest, "") if t is None else (rest[: t.start()], rest[t.start() :])
        hash_at = comment.rfind("#")
        if hash_at >= 0:
            atxt, name = comment[:hash_at], comment[hash_at:]
        else:
            atxt, name = comment, ""
        self.atxt_bytes += len(atxt.encode("utf-8", "surrogateescape"))
        self.name_bytes += len(name.encode("utf-8", "surrogateescape"))
        self.with_atxt += bool(atxt)
        self.with_name += len(name) > 1
        if tail:
            self.with_tail += 1
            self.tail_bytes += len(tail)
            self.tail_hist[len(tail)] += 1
            self.tail_chars += len(tail)
            self.tail_digits += sum(c.isdigit() for c in tail)
            for tm in _TAIL_TOKEN_RE.finditer(tail):
                key = tm[1] if tm[1] else "N"
                self.key_n[key] += 1
                self.key_bytes[key] += tm.end() - tm.start()
        self.chars += len(p)
        self.digits += sum(c.isdigit() for c in p)

    def summary(self) -> dict:
        pb = self.payload_bytes
        keys = {
            k: {
                "frames_share": _share(self.key_n[k], self.parsed),
                "mean_bytes": round(self.key_bytes[k] / self.key_n[k], 1),
                "bytes_share_of_payload": _share(self.key_bytes[k], pb),
            }
            for k, _ in self.key_bytes.most_common()
        }
        return {
            "frames": self.n,
            "payload_parse_ok_share": _share(self.parsed, self.n),
            "payload_bytes_mean": round(pb / self.n, 1) if self.n else 0,
            "head_latlon_symbol_bytes_mean": round(self.head_bytes / self.parsed, 1)
            if self.parsed
            else 0,
            "comment_text_bytes_mean": round(self.atxt_bytes / self.parsed, 1) if self.parsed else 0,
            "name_bytes_mean": round(self.name_bytes / self.parsed, 1) if self.parsed else 0,
            "tail_bytes_mean": round(self.tail_bytes / self.parsed, 1) if self.parsed else 0,
            "share_of_payload": {
                "head_latlon_symbol": _share(self.head_bytes, pb),
                "comment_text": _share(self.atxt_bytes, pb),
                "name": _share(self.name_bytes, pb),
                "tail": _share(self.tail_bytes, pb),
            },
            "frames_with_comment_text": _share(self.with_atxt, self.parsed),
            "frames_with_name": _share(self.with_name, self.parsed),
            "frames_with_tail": _share(self.with_tail, self.parsed),
            "tail_bytes_when_present": hist_summary(self.tail_hist),
            "digit_share_of_payload_chars": _share(self.digits, self.chars),
            "digit_share_of_tail_chars": _share(self.tail_digits, self.tail_chars),
            "tail_keys": keys,
        }


CTRL_PREFIXES = (
    ("{CET}", "time_sync_CET"),
    ("{SET}", "set_hops_SET"),
    ("{MCP}", "remote_io_MCP"),
    ("{mcp}", "remote_io_MCP"),
    ("{ping}", "ping_pong"),
    ("{pong}", "ping_pong"),
    ("RM1 ", "remote_mgmt_RM1"),
    (":sto", "store_notice"),
)


def ctrl_sub(payload: str) -> str:
    for prefix, name in CTRL_PREFIXES:
        if payload.startswith(prefix):
            return name
    return "other"


@dataclass
class CtrlStats:
    """Control text frames by sub-kind."""

    n: Counter = field(default_factory=Counter)
    frame_bytes: Counter = field(default_factory=Counter)
    payload_bytes: Counter = field(default_factory=Counter)

    def add(self, f: Frame) -> None:
        sub = ctrl_sub(f.payload)
        self.n[sub] += 1
        self.frame_bytes[sub] += f.length
        self.payload_bytes[sub] += f.payload_bytes

    def summary(self) -> dict:
        total = sum(self.n.values())
        return {
            sub: {
                "share_of_control_frames": _share(c, total),
                "mean_frame_bytes": round(self.frame_bytes[sub] / c, 1),
                "mean_payload_bytes": round(self.payload_bytes[sub] / c, 1),
            }
            for sub, c in self.n.most_common()
        }


@dataclass
class HeyStats:
    """HEY payloads (R<ncnt>; then one report per hop)."""

    n: int = 0
    dest: Counter = field(default_factory=Counter)
    payload_hist: Counter = field(default_factory=Counter)
    report_hist: Counter = field(default_factory=Counter)
    sum_payload: int = 0
    sum_reports: int = 0
    digits: int = 0
    chars: int = 0

    def add(self, f: Frame) -> None:
        self.n += 1
        self.dest[f.dest] += 1
        self.payload_hist[f.payload_bytes] += 1
        self.sum_payload += f.payload_bytes
        reports = max(f.payload.count(";") - 1, 0)
        self.report_hist[reports] += 1
        self.sum_reports += reports
        self.chars += len(f.payload)
        self.digits += sum(c.isdigit() for c in f.payload)

    def summary(self) -> dict:
        return {
            "frames": self.n,
            "destination_share": {k: _share(v, self.n) for k, v in self.dest.most_common(4)},
            "payload_bytes": hist_summary(self.payload_hist),
            "signal_reports_per_frame": hist_summary(self.report_hist),
            "digit_share_of_payload_chars": _share(self.digits, self.chars),
        }


@dataclass
class RepeatStats:
    """How often a distinct message repeats the payload of an earlier one."""

    n: int = 0
    same_as_last_of_origin: int = 0
    seen_before_any_origin: int = 0
    last: dict = field(default_factory=dict)  # origin -> payload hash
    seen: set = field(default_factory=set)

    def add(self, f: Frame) -> None:
        h = phash(f.payload)
        self.n += 1
        if self.last.get(f.origin) == h:
            self.same_as_last_of_origin += 1
        self.last[f.origin] = h
        if h in self.seen:
            self.seen_before_any_origin += 1
        else:
            self.seen.add(h)

    def summary(self) -> dict:
        return {
            "messages": self.n,
            "same_payload_as_previous_from_origin_share": _share(
                self.same_as_last_of_origin, self.n
            ),
            "payload_seen_before_share": _share(self.seen_before_any_origin, self.n),
            "distinct_payloads": len(self.seen),
        }


# ---------------------------------------------------------------- populations


@dataclass
class Population:
    """All counters of one (direction, events|messages) population."""

    detail: bool
    kinds: dict = field(default_factory=lambda: {k: KindStats() for k in KINDS})
    overall: KindStats = field(default_factory=KindStats)
    text: TextStats = field(default_factory=TextStats)
    pos: PosStats = field(default_factory=PosStats)
    hey: HeyStats = field(default_factory=HeyStats)
    ctrl: CtrlStats = field(default_factory=CtrlStats)
    repeats: dict = field(default_factory=lambda: {k: RepeatStats() for k in KINDS})
    malformed: int = 0
    rx_errors: int = 0
    mods: Counter = field(default_factory=Counter)  # "mod/country" of data frames
    fws: Counter = field(default_factory=Counter)  # originator firmware version of data frames

    def add(self, f: Frame) -> None:
        if f.kind == KIND_RXERR:
            self.rx_errors += 1
            return
        if f.kind == KIND_MALFORMED:
            self.malformed += 1
            return
        self.kinds[f.kind].add(f)
        self.overall.add(f)
        if f.kind not in (KIND_ACK, KIND_BAD):
            self.mods[f"{f.mod}/{f.country}"] += 1
            self.fws[f.fw] += 1
        if not self.detail:
            return
        if f.kind == KIND_TXT:
            self.text.add(f)
        elif f.kind == KIND_POS:
            self.pos.add(f)
        elif f.kind == KIND_HEY:
            self.hey.add(f)
        elif f.kind == KIND_CTRL:
            self.ctrl.add(f)
        if f.kind != KIND_ACK and f.kind != KIND_BAD:
            self.repeats[f.kind].add(f)

    def summary(self) -> dict:
        all_bytes = sum(k * v for k, v in self.overall.len_hist.items())
        all_toa = _toa_of_hist(self.overall.len_hist)
        out: dict = {
            "frames": self.overall.n,
            "malformed_lines": self.malformed,
            "rx_error_lines": self.rx_errors,
            "overall": kind_summary(self.overall, all_bytes, all_toa),
            "by_kind": {},
        }
        nd = sum(self.mods.values())
        if nd:
            out["modulation_country_share"] = {
                k: _share(v, nd) for k, v in self.mods.most_common(5)
            }
            out["firmware_version_share"] = {
                str(k): _share(v, nd) for k, v in self.fws.most_common(6)
            }
        for k in KINDS:
            ks = self.kinds[k]
            if ks.n:
                out["by_kind"][k] = kind_summary(ks, all_bytes, all_toa, is_ack=(k == KIND_ACK))
        # rolled-up text row: TXT + TXT_ACK + CTRL
        roll = KindStats()
        for k in TEXT_KINDS:
            _merge(roll, self.kinds[k])
        if roll.n:
            out["by_kind"]["TEXT_ALL"] = kind_summary(roll, all_bytes, all_toa)
        if self.detail:
            if self.text.n:
                out["text_payload"] = self.text.summary()
            if self.pos.n:
                out["position_payload"] = self.pos.summary()
            if self.hey.n:
                out["hey_payload"] = self.hey.summary()
            if self.ctrl.n:
                out["control_text"] = self.ctrl.summary()
            out["repeats"] = {
                k: self.repeats[k].summary() for k in KINDS if self.repeats[k].n
            }
        return out


def _merge(dst: KindStats, src: KindStats) -> None:
    dst.n += src.n
    dst.n_ok += src.n_ok
    dst.sum_path += src.sum_path
    dst.sum_dest += src.sum_dest
    dst.sum_payload += src.sum_payload
    dst.sum_len_ok += src.sum_len_ok
    for name in ("len_hist", "path_n_hist", "path_bytes_hist", "call_len_hist", "dest_kinds",
                 "payload_hist", "call_base_hist", "ssid_hist"):
        getattr(dst, name).update(getattr(src, name))
    for pn, r in src.by_pathn.items():
        row = dst.by_pathn.setdefault(pn, [0, 0, 0])
        for i in range(3):
            row[i] += r[i]


# ---------------------------------------------------------------- corpus level


@dataclass
class StreamInfo:
    """One capture file: time extent, active hours and airtime per direction."""

    dated: bool = False
    first: float | None = None
    last: float | None = None
    hours: set = field(default_factory=set)
    frames: Counter = field(default_factory=Counter)  # direction -> events
    toa: Counter = field(default_factory=Counter)  # direction -> seconds
    toa32: Counter = field(default_factory=Counter)  # same at preamble 32 (sensitivity)


class CorpusStats:
    """Accumulates every frame of the corpus."""

    def __init__(self) -> None:
        self.pops: dict[str, Population] = {}
        for d in (DIR_TX, DIR_MH):
            self.pops[f"{d}/events"] = Population(detail=False)
            self.pops[f"{d}/messages"] = Population(detail=True)
        self.seen: dict[str, set] = {DIR_TX: set(), DIR_MH: set()}
        self.streams: dict[int, StreamInfo] = {}
        self.calls: set[str] = set()
        self.files_scanned = 0
        self.files_with_frames = 0
        self.lines_candidate = 0
        self.lines_duplicate = 0
        self.zip_members = 0

    def add(self, stream: int, f: Frame, ts: float | None, dated: bool) -> None:
        d = f.direction
        info = self.streams.setdefault(stream, StreamInfo(dated=dated))
        if f.kind == KIND_RXERR:
            self.pops[f"{d}/events"].add(f)
            return
        info.frames[d] += 1
        if f.kind != KIND_MALFORMED:
            info.toa[d] += toa_for(f.length)
            info.toa32[d] += toa_for(f.length, TOA_S_P32)
        if ts is not None:
            info.first = ts if info.first is None else min(info.first, ts)
            info.last = ts if info.last is None else max(info.last, ts)
            info.hours.add(int(ts // 3600))
        self.pops[f"{d}/events"].add(f)
        if f.kind == KIND_MALFORMED:
            return
        for c in f.path:
            self.calls.add(c)
        if f.dest and dest_kind(f.dest) == "dm":
            self.calls.add(f.dest)
        key = (f.origin, f.msg_id, f.ftype)
        if key not in self.seen[d]:
            self.seen[d].add(key)
            self.pops[f"{d}/messages"].add(f)

    def _sensitivity(self, timed: list) -> dict:
        """Airtime figures if the preamble were the 32 symbol fallback instead of 8."""
        hrs = sum(len(s.hours) for s in timed)
        out: dict = {
            "preamble_symbols": MC_PREAMBLE_FALLBACK,
            "toa_ms_by_length": {str(n): round(TOA_S_P32[n] * 1000, 1) for n in AIRTIME_POINTS},
            "check_255_bytes_s": round(lora_toa_s(255, preamble=MC_PREAMBLE_FALLBACK), 3),
            "per_capture_day": {},
        }
        for d in (DIR_TX, DIR_MH):
            toa = sum(s.toa32[d] for s in timed)
            out["per_capture_day"][d] = {
                "airtime_s_per_capture_day": round(toa / hrs * 24, 1) if hrs else 0,
                "duty_cycle_of_active_hours": round(toa / (hrs * 3600), 4) if hrs else 0,
            }
        mh = self.pops[f"{DIR_MH}/events"]
        tot = sum(v * toa_for(k, TOA_S_P32) for k, v in mh.overall.len_hist.items())
        out["heard_airtime_share_by_kind"] = {
            k: _share(sum(v * toa_for(n, TOA_S_P32) for n, v in ks.len_hist.items()), tot)
            for k, ks in mh.kinds.items()
            if ks.n
        }
        return out

    # ------------------------------------------------------------ summary

    def summary(self) -> dict:
        dated = [s for s in self.streams.values() if s.dated and s.first is not None]
        first = min((s.first for s in dated), default=None)
        last = max((s.last for s in dated), default=None)
        active_hours = sum(len(s.hours) for s in self.streams.values())
        timed = [s for s in self.streams.values() if s.hours]

        def per_day(direction: str) -> dict:
            toa = sum(s.toa[direction] for s in timed)
            hrs = sum(len(s.hours) for s in timed)
            frames = sum(s.frames[direction] for s in timed)
            busy = sorted(
                s.toa[direction] / (len(s.hours) * 3600) for s in timed if len(s.hours) >= 6
            )
            out = {
                "airtime_s_total": round(toa, 1),
                "active_capture_hours": hrs,
                "airtime_s_per_capture_day": round(toa / hrs * 24, 1) if hrs else 0,
                "frames_per_capture_day": round(frames / hrs * 24, 1) if hrs else 0,
                "duty_cycle_of_active_hours": round(toa / (hrs * 3600), 4) if hrs else 0,
            }
            if busy:
                out["per_stream_duty_cycle"] = {
                    "streams": len(busy),
                    "p10": round(busy[len(busy) // 10], 4),
                    "p50": round(busy[len(busy) // 2], 4),
                    "p90": round(busy[(len(busy) * 9) // 10], 4),
                    "max": round(busy[-1], 4),
                }
            return out

        ev = sorted((sum(s.frames.values()) for s in self.streams.values()), reverse=True)
        ev_total = sum(ev) or 1
        return {
            "meta": {
                "files_scanned": self.files_scanned,
                "streams_with_frames": len(self.streams),
                "zip_members_scanned": self.zip_members,
                "candidate_lines": self.lines_candidate,
                "duplicate_lines_dropped": self.lines_duplicate,
                "frame_events": sum(
                    self.pops[f"{d}/events"].overall.n for d in (DIR_TX, DIR_MH)
                ),
                "distinct_messages": {
                    d: len(self.seen[d]) for d in (DIR_TX, DIR_MH)
                },
                "distinct_callsigns": len(self.calls),
                "dated_streams": len(dated),
                "undated_streams": len(self.streams) - len(dated),
                "time_span_first_utc": _iso(first),
                "time_span_last_utc": _iso(last),
                "time_span_days": round((last - first) / 86400, 1) if first and last else None,
                "active_capture_hours_total": active_hours,
                "rx_error_lines": self.pops[f"{DIR_MH}/events"].rx_errors,
                "largest_stream_share_of_events": round(ev[0] / ev_total, 3) if ev else 0,
                "top3_streams_share_of_events": round(sum(ev[:3]) / ev_total, 3),
            },
            "airtime_model": airtime_model(),
            "airtime_sensitivity_preamble_32": self._sensitivity(timed),
            "airtime_per_capture_day": {d: per_day(d) for d in (DIR_TX, DIR_MH)},
            "populations": {name: pop.summary() for name, pop in self.pops.items()},
        }


def _iso(ts: float | None) -> str | None:
    if ts is None:
        return None
    from datetime import datetime, timezone

    return datetime.fromtimestamp(ts, timezone.utc).strftime("%Y-%m-%dT%H:%MZ")


AIRTIME_POINTS = (0, 12, 30, 60, 100, 150, 200, 255)


def airtime_model() -> dict:
    """Parameters of the ToA model and a few reference points."""
    pts = AIRTIME_POINTS
    return {
        "sf": MC_SF,
        "bw_hz": MC_BW_HZ,
        "coding_rate": f"4/{MC_CR_DEN}",
        "preamble_symbols": MC_PREAMBLE,
        "explicit_header": True,
        "crc": True,
        "symbol_time_ms": round(2**MC_SF / MC_BW_HZ * 1000, 3),
        "toa_ms_by_length": {str(n): round(TOA_S[n] * 1000, 1) for n in pts},
        "toa_step_ms": round(6 * 2**MC_SF / MC_BW_HZ * 1000, 2),
        "check_255_bytes_s": round(lora_toa_s(255), 3),
    }

